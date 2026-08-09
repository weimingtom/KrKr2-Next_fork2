/**
 * @file PopMenuOverlay.cpp
 * @brief GLES overlay popup menu for MenuItem.TrackPopup on SDL hosts.
 *
 * Behavior mirrors the Cocos TVPInGameMenuForm: nested list, submenu drill-in,
 * leaf OnClick, Esc/back to pop.
 */

#include "PopMenuOverlay.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <spdlog/spdlog.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <GLES3/gl3.h>
#include <SDL2/SDL.h>

#include "tjsCommHead.h"
#include "Application.h"
#include "SysInitImpl.h"
#include "MainScene.h"
#include "TickCount.h"
#include "RenderManager.h"
#include "FontImpl.h"
#include "MenuItemImpl.h"
#include "krkr_egl_context.h"
#include "tjsGlobalStringMap.h"
#include "BinaryStream.h"

extern void TVPForceSwapBuffer();

namespace {

bool s_popMenuActive = false;

struct MenuRow {
    tTJSNI_MenuItem *item = nullptr;
    ttstr caption;
    bool separator = false;
    bool is_back = false;
    bool has_children = false;
    bool enabled = true;
};

struct PopMenuState {
    std::vector<tTJSNI_MenuItem *> stack;
    std::vector<MenuRow> rows;
    int selected = 0;
    int scroll = 0;
    bool done = false;
    bool dirty = true;
};

struct FontBundle {
    FT_Face face = nullptr;
    std::vector<uint8_t> blob;
};

struct GlResources {
    GLuint program = 0;
    GLuint vbo = 0;
    GLuint tex = 0;
    GLint u_tex = -1;
    GLint u_flipy = -1;
    GLint u_uvscale = -1;
    int tex_w = 0;
    int tex_h = 0;
};

void BlendPixel(uint8_t *dst, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
    if(sa == 0)
        return;
    if(sa == 255) {
        dst[0] = sr;
        dst[1] = sg;
        dst[2] = sb;
        dst[3] = 255;
        return;
    }
    const int inv = 255 - sa;
    dst[0] = static_cast<uint8_t>((sr * sa + dst[0] * inv) / 255);
    dst[1] = static_cast<uint8_t>((sg * sa + dst[1] * inv) / 255);
    dst[2] = static_cast<uint8_t>((sb * sa + dst[2] * inv) / 255);
    dst[3] = static_cast<uint8_t>(
        std::min(255, static_cast<int>(dst[3]) + sa));
}

void FillRect(std::vector<uint8_t> &buf, int w, int h, int x0, int y0, int x1,
              int y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(w, x1);
    y1 = std::min(h, y1);
    for(int y = y0; y < y1; ++y) {
        uint8_t *row = buf.data() + (y * w + x0) * 4;
        for(int x = x0; x < x1; ++x) {
            BlendPixel(row, r, g, b, a);
            row += 4;
        }
    }
}

bool LoadMenuFont(FontBundle &font) {
    FT_Library lib = TVPGetFontLibrary();
    if(!lib)
        return false;

    const ttstr &def = TVPGetDefaultFontName();
    tTJSBinaryStream *stream = TVPCreateFontStream(def);
    if(!stream) {
        // Last-ditch: open a few known ROCKNIX / Linux paths.
        static const char *kPaths[] = {
            "/storage/.config/scummvm/themes/themes/fonts-cjk/NotoSansSC-Regular.otf",
            "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
            "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
            "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
            nullptr,
        };
        for(int i = 0; kPaths[i]; ++i) {
            if(FT_New_Face(lib, kPaths[i], 0, &font.face) == 0)
                return true;
        }
        return false;
    }

    const tjs_uint64 size = stream->GetSize();
    if(size == 0 || size > 64 * 1024 * 1024) {
        delete stream;
        return false;
    }
    font.blob.resize(static_cast<size_t>(size));
    stream->Read(font.blob.data(), static_cast<tjs_uint>(size));
    delete stream;

    TVPFontNamePathInfo *info = TVPFindFont(def);
    const int face_index = info ? info->Index : 0;
    if(FT_New_Memory_Face(lib, font.blob.data(),
                          static_cast<FT_Long>(font.blob.size()), face_index,
                          &font.face) != 0) {
        font.face = nullptr;
        return false;
    }
    return true;
}

void DrawTextFT(FontBundle &font, std::vector<uint8_t> &buf, int w, int h,
                int x, int baseline_y, const ttstr &text, uint8_t r, uint8_t g,
                uint8_t b, int pixel_size) {
    if(!font.face || text.IsEmpty())
        return;
    FT_Set_Pixel_Sizes(font.face, 0, pixel_size);
    int pen_x = x;
    const tjs_char *p = text.c_str();
    while(*p) {
        const FT_ULong ch = static_cast<FT_ULong>(*p++);
        if(FT_Load_Char(font.face, ch, FT_LOAD_RENDER))
            continue;
        FT_GlyphSlot slot = font.face->glyph;
        const FT_Bitmap &bm = slot->bitmap;
        const int ox = pen_x + slot->bitmap_left;
        const int oy = baseline_y - slot->bitmap_top;
        for(unsigned row = 0; row < bm.rows; ++row) {
            const int dy = oy + static_cast<int>(row);
            if(dy < 0 || dy >= h)
                continue;
            const uint8_t *src = bm.buffer + row * bm.pitch;
            for(unsigned col = 0; col < bm.width; ++col) {
                const int dx = ox + static_cast<int>(col);
                if(dx < 0 || dx >= w)
                    continue;
                const uint8_t cover = (bm.pixel_mode == FT_PIXEL_MODE_GRAY)
                    ? src[col]
                    : (src[col / 8] & (0x80 >> (col % 8)) ? 255 : 0);
                if(!cover)
                    continue;
                uint8_t *dst = buf.data() + (dy * w + dx) * 4;
                BlendPixel(dst, r, g, b, cover);
            }
        }
        pen_x += static_cast<int>(slot->advance.x >> 6);
    }
}

GLuint CompileShader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        spdlog::error("PopMenu shader compile: {}", log);
    }
    return s;
}

bool InitGl(GlResources &gl) {
    if(gl.program)
        return true;
    const char *vs = R"(#version 300 es
        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aUV;
        uniform float uFlipY;
        uniform vec2 uUVScale;
        out vec2 vUV;
        void main() {
            gl_Position = vec4(aPos, 0.0, 1.0);
            vec2 uv = aUV * uUVScale;
            vUV = vec2(uv.x, mix(uv.y, uUVScale.y - uv.y, uFlipY));
        }
    )";
    const char *fs = R"(#version 300 es
        precision mediump float;
        in vec2 vUV;
        out vec4 fragColor;
        uniform sampler2D uTex;
        void main() { fragColor = texture(uTex, vUV); }
    )";
    GLuint vsh = CompileShader(GL_VERTEX_SHADER, vs);
    GLuint fsh = CompileShader(GL_FRAGMENT_SHADER, fs);
    gl.program = glCreateProgram();
    glAttachShader(gl.program, vsh);
    glAttachShader(gl.program, fsh);
    glLinkProgram(gl.program);
    glDeleteShader(vsh);
    glDeleteShader(fsh);
    GLint ok = 0;
    glGetProgramiv(gl.program, GL_LINK_STATUS, &ok);
    if(!ok) {
        spdlog::error("PopMenu program link failed");
        return false;
    }
    gl.u_tex = glGetUniformLocation(gl.program, "uTex");
    gl.u_flipy = glGetUniformLocation(gl.program, "uFlipY");
    gl.u_uvscale = glGetUniformLocation(gl.program, "uUVScale");

    const float quad[] = {
        -1.f, -1.f, 0.f, 1.f, 1.f, -1.f, 1.f, 1.f,
        -1.f, 1.f,  0.f, 0.f, 1.f, 1.f,  1.f, 0.f,
    };
    glGenBuffers(1, &gl.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, gl.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glGenTextures(1, &gl.tex);
    glBindTexture(GL_TEXTURE_2D, gl.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void DestroyGl(GlResources &gl) {
    if(gl.tex)
        glDeleteTextures(1, &gl.tex);
    if(gl.vbo)
        glDeleteBuffers(1, &gl.vbo);
    if(gl.program)
        glDeleteProgram(gl.program);
    gl = {};
}

void RebuildRows(PopMenuState &st) {
    st.rows.clear();
    if(st.stack.empty())
        return;
    tTJSNI_MenuItem *cur = st.stack.back();
    const ttstr sep = TJS::TJSMapGlobalStringMap(TJS_W("-"));

    if(st.stack.size() > 1) {
        MenuRow back;
        back.is_back = true;
        back.caption = ttstr(TJS_W("< Back"));
        back.enabled = true;
        st.rows.push_back(back);
    }

    const auto &children = cur->GetChildren();
    for(tTJSNI_BaseMenuItem *base : children) {
        auto *item = static_cast<tTJSNI_MenuItem *>(base);
        if(!item || !item->GetVisible())
            continue;
        ttstr caption;
        item->GetCaption(caption);
        if(caption.IsEmpty() || caption == TJS_W("+"))
            continue;
        MenuRow row;
        row.item = item;
        row.caption = caption;
        if(caption == sep || caption == TJS_W("-")) {
            row.separator = true;
            row.enabled = false;
        } else {
            row.has_children = !item->GetChildren().empty();
            row.enabled = item->GetEnabled();
            if(item->GetChecked() || item->GetRadio() || item->GetGroup() > 0) {
                // Prefix check mark for visual parity with Cocos checkboxes.
                if(item->GetChecked())
                    row.caption = ttstr(TJS_W("✓ ")) + caption;
                else if(item->GetRadio() || item->GetGroup() > 0)
                    row.caption = ttstr(TJS_W("○ ")) + caption;
            }
            if(row.has_children)
                row.caption = row.caption + ttstr(TJS_W("  >"));
        }
        st.rows.push_back(row);
    }

    // Select first enabled row.
    st.selected = 0;
    for(int i = 0; i < static_cast<int>(st.rows.size()); ++i) {
        if(!st.rows[i].separator && st.rows[i].enabled) {
            st.selected = i;
            break;
        }
    }
    st.scroll = 0;
    st.dirty = true;
}

void EnsureSelectionVisible(PopMenuState &st, int visible_count) {
    if(visible_count <= 0)
        return;
    if(st.selected < st.scroll)
        st.scroll = st.selected;
    if(st.selected >= st.scroll + visible_count)
        st.scroll = st.selected - visible_count + 1;
    if(st.scroll < 0)
        st.scroll = 0;
}

void MoveSelection(PopMenuState &st, int delta) {
    if(st.rows.empty())
        return;
    const int n = static_cast<int>(st.rows.size());
    int idx = st.selected;
    for(int guard = 0; guard < n; ++guard) {
        idx = (idx + delta + n) % n;
        if(!st.rows[idx].separator &&
           (st.rows[idx].enabled || st.rows[idx].is_back)) {
            st.selected = idx;
            st.dirty = true;
            return;
        }
    }
}

void ActivateSelection(PopMenuState &st) {
    if(st.selected < 0 || st.selected >= static_cast<int>(st.rows.size()))
        return;
    const MenuRow &row = st.rows[st.selected];
    if(row.separator || (!row.enabled && !row.is_back))
        return;

    if(row.is_back) {
        if(st.stack.size() > 1) {
            st.stack.pop_back();
            RebuildRows(st);
        } else {
            st.done = true;
        }
        return;
    }

    if(row.has_children && row.item) {
        st.stack.push_back(row.item);
        RebuildRows(st);
        return;
    }

    if(!row.item)
        return;

    // Cocos: radio/group → OnClick + dismiss; checked checkbox → OnClick keep;
    // plain leaf → OnClick + dismiss.
    const bool radioish = row.item->GetRadio() || row.item->GetGroup() > 0;
    const bool checked_stay = row.item->GetChecked() && !radioish;
    row.item->OnClick();
    if(checked_stay) {
        RebuildRows(st);
    } else {
        st.done = true;
    }
}

void GoBack(PopMenuState &st) {
    if(st.stack.size() > 1) {
        st.stack.pop_back();
        RebuildRows(st);
    } else {
        st.done = true;
    }
}

struct Layout {
    int surf_w = 0;
    int surf_h = 0;
    int panel_x = 0;
    int panel_y = 0;
    int panel_w = 0;
    int panel_h = 0;
    int title_h = 0;
    int row_h = 0;
    int pad = 0;
    int font_px = 0;
    int visible_rows = 0;
};

Layout ComputeLayout(int surf_w, int surf_h) {
    Layout L;
    L.surf_w = surf_w;
    L.surf_h = surf_h;
    L.pad = std::max(8, surf_w / 80);
    L.font_px = std::max(16, std::min(28, surf_h / 24));
    L.row_h = L.font_px + L.pad * 2;
    L.title_h = L.row_h + L.pad;
    L.panel_w = std::min(surf_w - L.pad * 2, std::max(280, surf_w * 3 / 4));
    L.panel_h = std::min(surf_h - L.pad * 2, std::max(200, surf_h * 3 / 4));
    L.panel_x = (surf_w - L.panel_w) / 2;
    L.panel_y = (surf_h - L.panel_h) / 2;
    L.visible_rows =
        std::max(1, (L.panel_h - L.title_h - L.pad) / L.row_h);
    return L;
}

int HitTestRow(const PopMenuState &st, const Layout &L, int x, int y) {
    if(x < L.panel_x || y < L.panel_y || x >= L.panel_x + L.panel_w ||
       y >= L.panel_y + L.panel_h)
        return -2; // outside panel
    const int body_y = L.panel_y + L.title_h;
    if(y < body_y)
        return -1;
    const int rel = (y - body_y) / L.row_h;
    const int idx = st.scroll + rel;
    if(idx < 0 || idx >= static_cast<int>(st.rows.size()))
        return -1;
    if(rel >= L.visible_rows)
        return -1;
    return idx;
}

void RenderFrame(PopMenuState &st, FontBundle &font, GlResources &gl,
                 const Layout &L) {
    EnsureSelectionVisible(st, L.visible_rows);
    std::vector<uint8_t> pixels(static_cast<size_t>(L.surf_w) * L.surf_h * 4,
                                0);
    // Dim full-screen backdrop.
    FillRect(pixels, L.surf_w, L.surf_h, 0, 0, L.surf_w, L.surf_h, 0, 0, 0,
             180);
    // Panel.
    FillRect(pixels, L.surf_w, L.surf_h, L.panel_x, L.panel_y,
             L.panel_x + L.panel_w, L.panel_y + L.panel_h, 36, 36, 42, 240);
    // Title bar.
    FillRect(pixels, L.surf_w, L.surf_h, L.panel_x, L.panel_y,
             L.panel_x + L.panel_w, L.panel_y + L.title_h, 50, 50, 60, 255);

    ttstr title;
    if(!st.stack.empty())
        st.stack.back()->GetCaption(title);
    if(title.IsEmpty())
        title = ttstr(TJS_W("Menu"));
    DrawTextFT(font, pixels, L.surf_w, L.surf_h, L.panel_x + L.pad,
               L.panel_y + L.title_h - L.pad - 2, title, 230, 230, 235,
               L.font_px);

    const int body_y = L.panel_y + L.title_h;
    for(int vis = 0; vis < L.visible_rows; ++vis) {
        const int idx = st.scroll + vis;
        if(idx >= static_cast<int>(st.rows.size()))
            break;
        const MenuRow &row = st.rows[idx];
        const int y0 = body_y + vis * L.row_h;
        const int y1 = y0 + L.row_h;
        if(row.separator) {
            const int mid = (y0 + y1) / 2;
            FillRect(pixels, L.surf_w, L.surf_h, L.panel_x + L.pad, mid,
                     L.panel_x + L.panel_w - L.pad, mid + 2, 90, 90, 100, 200);
            continue;
        }
        if(idx == st.selected) {
            FillRect(pixels, L.surf_w, L.surf_h, L.panel_x + 2, y0,
                     L.panel_x + L.panel_w - 2, y1, 70, 110, 180, 220);
        }
        uint8_t tr = 235, tg = 235, tb = 240;
        if(!row.enabled && !row.is_back) {
            tr = tg = tb = 120;
        }
        DrawTextFT(font, pixels, L.surf_w, L.surf_h, L.panel_x + L.pad,
                   y1 - L.pad - 2, row.caption, tr, tg, tb, L.font_px);
    }

    auto &egl = krkr::GetEngineEGLContext();
    egl.MakeCurrent();
    if(!InitGl(gl))
        return;

    glViewport(0, 0, L.surf_w, L.surf_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glBindTexture(GL_TEXTURE_2D, gl.tex);
    if(gl.tex_w != L.surf_w || gl.tex_h != L.surf_h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, L.surf_w, L.surf_h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, pixels.data());
        gl.tex_w = L.surf_w;
        gl.tex_h = L.surf_h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, L.surf_w, L.surf_h, GL_RGBA,
                        GL_UNSIGNED_BYTE, pixels.data());
    }

    glUseProgram(gl.program);
    glUniform1i(gl.u_tex, 0);
    glUniform1f(gl.u_flipy, 0.f);
    glUniform2f(gl.u_uvscale, 1.f, 1.f);
    glBindBuffer(GL_ARRAY_BUFFER, gl.vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void *>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void *>(2 * sizeof(float)));
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUseProgram(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_BLEND);

    egl.MarkFrameDirty();
    st.dirty = false;
}

void ScalePointer(SDL_Window *window, int &x, int &y) {
    int ww = 1, wh = 1, dw = 1, dh = 1;
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    x = static_cast<int>(x * (static_cast<double>(dw) / std::max(ww, 1)));
    y = static_cast<int>(y * (static_cast<double>(dh) / std::max(wh, 1)));
}

void PumpMenuInput(PopMenuState &st, const Layout &L, SDL_Window *window) {
    SDL_Event ev{};
    while(SDL_PollEvent(&ev)) {
        switch(ev.type) {
            case SDL_QUIT:
                TVPTerminateAsync(0);
                st.done = true;
                break;
            case SDL_KEYDOWN: {
                const SDL_Keycode k = ev.key.keysym.sym;
                if(k == SDLK_ESCAPE || k == SDLK_AC_BACK) {
                    GoBack(st);
                } else if(k == SDLK_UP || k == SDLK_w) {
                    MoveSelection(st, -1);
                } else if(k == SDLK_DOWN || k == SDLK_s) {
                    MoveSelection(st, 1);
                } else if(k == SDLK_RETURN || k == SDLK_KP_ENTER ||
                          k == SDLK_SPACE || k == SDLK_z) {
                    ActivateSelection(st);
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN: {
                if(ev.button.button != SDL_BUTTON_LEFT)
                    break;
                int x = ev.button.x;
                int y = ev.button.y;
                ScalePointer(window, x, y);
                const int hit = HitTestRow(st, L, x, y);
                if(hit == -2) {
                    GoBack(st);
                } else if(hit >= 0) {
                    st.selected = hit;
                    st.dirty = true;
                    ActivateSelection(st);
                }
                break;
            }
            case SDL_MOUSEMOTION: {
                int x = ev.motion.x;
                int y = ev.motion.y;
                ScalePointer(window, x, y);
                const int hit = HitTestRow(st, L, x, y);
                if(hit >= 0 && hit != st.selected && !st.rows[hit].separator) {
                    st.selected = hit;
                    st.dirty = true;
                }
                break;
            }
            default:
                break;
        }
    }
}

} // namespace

bool TVPIsPopMenuActive() { return s_popMenuActive; }

void TVPShowPopMenuOverlay(tTJSNI_MenuItem *menu) {
    if(!menu) {
        spdlog::warn("TVPShowPopMenuOverlay: null menu");
        return;
    }

    auto &egl = krkr::GetEngineEGLContext();
    auto *window = static_cast<SDL_Window *>(egl.GetSDLWindow());
    if(!window || !egl.IsValid()) {
        spdlog::warn("TVPShowPopMenuOverlay: no SDL/EGL window");
        return;
    }

    s_popMenuActive = true;
    spdlog::info("TVPShowPopMenuOverlay: enter");

    FontBundle font;
    if(!LoadMenuFont(font))
        spdlog::warn("TVPShowPopMenuOverlay: font load failed; glyphs may be empty");

    GlResources gl;
    PopMenuState st;
    st.stack.push_back(menu);
    RebuildRows(st);

    while(!st.done) {
        if((::Application && ::Application->IsTarminate()) || TVPTerminated) {
            break;
        }

        const int surf_w = static_cast<int>(std::max(1u, egl.GetWidth()));
        const int surf_h = static_cast<int>(std::max(1u, egl.GetHeight()));
        const Layout layout = ComputeLayout(surf_w, surf_h);

        PumpMenuInput(st, layout, window);
        if(st.done)
            break;

        if(::Application)
            ::Application->Run();

        const int remain = TVPDrawSceneOnce(30);
        iTVPTexture2D::RecycleProcess();

        RenderFrame(st, font, gl, layout);
        TVPForceSwapBuffer();

        if(remain > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(remain));
        else
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    DestroyGl(gl);
    if(font.face)
        FT_Done_Face(font.face);

    s_popMenuActive = false;
    spdlog::info("TVPShowPopMenuOverlay: leave");
}
