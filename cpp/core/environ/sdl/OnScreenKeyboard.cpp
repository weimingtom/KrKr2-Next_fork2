/**
 * @file OnScreenKeyboard.cpp
 * @brief Non-blocking ASCII GLES on-screen keyboard.
 */

#include "OnScreenKeyboard.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <GLES3/gl3.h>

#include "tjsCommHead.h"
#include "WindowIntf.h"
#include "WindowImpl.h"
#include "EventIntf.h"
#include "FontImpl.h"
#include "BinaryStream.h"
#include "krkr_egl_context.h"

namespace {

enum class KeyAction : uint8_t {
    Char,
    Shift,
    ModeLetters,
    ModeSymbols,
    Backspace,
    Space,
    Done,
    Enter,
};

struct KeyDef {
    const char *label; // UTF-8 display (ASCII)
    KeyAction action;
    char output; // for Char; 0 otherwise
    float width_units; // 1.0 = normal key
};

struct KeyGeom {
    KeyDef def{};
    char label[8]{};
    int x = 0, y = 0, w = 0, h = 0;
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

struct OskState {
    bool visible = false;
    bool shift = false;
    bool symbols = false;
    tTJSNI_Window *target = nullptr;
    int pressed = -1;
    int hover = -1;
    bool dirty = true;
    std::vector<KeyGeom> keys;
    int surf_w = 0;
    int surf_h = 0;
    int panel_y = 0;
};

OskState g_osk;
FontBundle g_font;
GlResources g_gl;
bool g_font_tried = false;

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
    dst[3] =
        static_cast<uint8_t>(std::min(255, static_cast<int>(dst[3]) + sa));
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

bool LoadFont() {
    if(g_font.face)
        return true;
    if(g_font_tried)
        return false;
    g_font_tried = true;

    FT_Library lib = TVPGetFontLibrary();
    if(!lib)
        return false;

    const ttstr &def = TVPGetDefaultFontName();
    tTJSBinaryStream *stream = TVPCreateFontStream(def);
    if(stream) {
        const tjs_uint64 size = stream->GetSize();
        if(size > 0 && size <= 64 * 1024 * 1024) {
            g_font.blob.resize(static_cast<size_t>(size));
            stream->Read(g_font.blob.data(), static_cast<tjs_uint>(size));
            delete stream;
            TVPFontNamePathInfo *info = TVPFindFont(def);
            const int face_index = info ? info->Index : 0;
            if(FT_New_Memory_Face(lib, g_font.blob.data(),
                                  static_cast<FT_Long>(g_font.blob.size()),
                                  face_index, &g_font.face) == 0)
                return true;
            g_font.face = nullptr;
        } else {
            delete stream;
        }
    }

    static const char *kPaths[] = {
        "/storage/.config/scummvm/themes/themes/fonts-cjk/NotoSansSC-Regular.otf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        nullptr,
    };
    for(int i = 0; kPaths[i]; ++i) {
        if(FT_New_Face(lib, kPaths[i], 0, &g_font.face) == 0)
            return true;
    }
    return false;
}

void DrawTextFT(std::vector<uint8_t> &buf, int w, int h, int x, int baseline_y,
                const char *utf8, uint8_t r, uint8_t g, uint8_t b,
                int pixel_size) {
    if(!g_font.face || !utf8 || !*utf8)
        return;
    FT_Set_Pixel_Sizes(g_font.face, 0, pixel_size);
    int pen_x = x;
    // ASCII-only labels for OSK keys.
    for(const unsigned char *p = reinterpret_cast<const unsigned char *>(utf8);
        *p; ++p) {
        if(FT_Load_Char(g_font.face, *p, FT_LOAD_RENDER))
            continue;
        FT_GlyphSlot slot = g_font.face->glyph;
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
                BlendPixel(buf.data() + (dy * w + dx) * 4, r, g, b, cover);
            }
        }
        pen_x += static_cast<int>(slot->advance.x >> 6);
    }
}

int MeasureAsciiWidth(const char *utf8, int pixel_size) {
    if(!g_font.face || !utf8)
        return static_cast<int>(std::strlen(utf8 ? utf8 : "")) * pixel_size / 2;
    FT_Set_Pixel_Sizes(g_font.face, 0, pixel_size);
    int width = 0;
    for(const unsigned char *p = reinterpret_cast<const unsigned char *>(utf8);
        *p; ++p) {
        if(FT_Load_Char(g_font.face, *p, FT_LOAD_DEFAULT) == 0)
            width += static_cast<int>(g_font.face->glyph->advance.x >> 6);
    }
    return width;
}

GLuint CompileShader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

bool InitGl() {
    if(g_gl.program)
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
    g_gl.program = glCreateProgram();
    glAttachShader(g_gl.program, vsh);
    glAttachShader(g_gl.program, fsh);
    glLinkProgram(g_gl.program);
    glDeleteShader(vsh);
    glDeleteShader(fsh);
    GLint ok = 0;
    glGetProgramiv(g_gl.program, GL_LINK_STATUS, &ok);
    if(!ok)
        return false;
    g_gl.u_tex = glGetUniformLocation(g_gl.program, "uTex");
    g_gl.u_flipy = glGetUniformLocation(g_gl.program, "uFlipY");
    g_gl.u_uvscale = glGetUniformLocation(g_gl.program, "uUVScale");
    const float quad[] = {
        -1.f, -1.f, 0.f, 1.f, 1.f, -1.f, 1.f, 1.f,
        -1.f, 1.f,  0.f, 0.f, 1.f, 1.f,  1.f, 0.f,
    };
    glGenBuffers(1, &g_gl.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_gl.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glGenTextures(1, &g_gl.tex);
    glBindTexture(GL_TEXTURE_2D, g_gl.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

char ShiftChar(char c, bool shift) {
    if(!shift)
        return c;
    if(c >= 'a' && c <= 'z')
        return static_cast<char>(c - 'a' + 'A');
    switch(c) {
        case '1':
            return '!';
        case '2':
            return '@';
        case '3':
            return '#';
        case '4':
            return '$';
        case '5':
            return '%';
        case '6':
            return '^';
        case '7':
            return '&';
        case '8':
            return '*';
        case '9':
            return '(';
        case '0':
            return ')';
        case '-':
            return '_';
        case '=':
            return '+';
        case '[':
            return '{';
        case ']':
            return '}';
        case '\\':
            return '|';
        case ';':
            return ':';
        case '\'':
            return '"';
        case ',':
            return '<';
        case '.':
            return '>';
        case '/':
            return '?';
        case '`':
            return '~';
        default:
            return c;
    }
}

void AddRow(std::vector<std::vector<KeyDef>> &rows,
            std::initializer_list<KeyDef> defs) {
    rows.emplace_back(defs);
}

void BuildKeyDefs(std::vector<std::vector<KeyDef>> &rows, bool symbols,
                  bool /*shift*/) {
    rows.clear();
    if(!symbols) {
        AddRow(rows,
               { { "1", KeyAction::Char, '1', 1 },
                 { "2", KeyAction::Char, '2', 1 },
                 { "3", KeyAction::Char, '3', 1 },
                 { "4", KeyAction::Char, '4', 1 },
                 { "5", KeyAction::Char, '5', 1 },
                 { "6", KeyAction::Char, '6', 1 },
                 { "7", KeyAction::Char, '7', 1 },
                 { "8", KeyAction::Char, '8', 1 },
                 { "9", KeyAction::Char, '9', 1 },
                 { "0", KeyAction::Char, '0', 1 } });
        AddRow(rows,
               { { "q", KeyAction::Char, 'q', 1 },
                 { "w", KeyAction::Char, 'w', 1 },
                 { "e", KeyAction::Char, 'e', 1 },
                 { "r", KeyAction::Char, 'r', 1 },
                 { "t", KeyAction::Char, 't', 1 },
                 { "y", KeyAction::Char, 'y', 1 },
                 { "u", KeyAction::Char, 'u', 1 },
                 { "i", KeyAction::Char, 'i', 1 },
                 { "o", KeyAction::Char, 'o', 1 },
                 { "p", KeyAction::Char, 'p', 1 } });
        AddRow(rows,
               { { "a", KeyAction::Char, 'a', 1 },
                 { "s", KeyAction::Char, 's', 1 },
                 { "d", KeyAction::Char, 'd', 1 },
                 { "f", KeyAction::Char, 'f', 1 },
                 { "g", KeyAction::Char, 'g', 1 },
                 { "h", KeyAction::Char, 'h', 1 },
                 { "j", KeyAction::Char, 'j', 1 },
                 { "k", KeyAction::Char, 'k', 1 },
                 { "l", KeyAction::Char, 'l', 1 } });
        AddRow(rows,
               { { "Shift", KeyAction::Shift, 0, 1.5f },
                 { "z", KeyAction::Char, 'z', 1 },
                 { "x", KeyAction::Char, 'x', 1 },
                 { "c", KeyAction::Char, 'c', 1 },
                 { "v", KeyAction::Char, 'v', 1 },
                 { "b", KeyAction::Char, 'b', 1 },
                 { "n", KeyAction::Char, 'n', 1 },
                 { "m", KeyAction::Char, 'm', 1 },
                 { "Bksp", KeyAction::Backspace, 0, 1.5f } });
    } else {
        AddRow(rows,
               { { "1", KeyAction::Char, '1', 1 },
                 { "2", KeyAction::Char, '2', 1 },
                 { "3", KeyAction::Char, '3', 1 },
                 { "4", KeyAction::Char, '4', 1 },
                 { "5", KeyAction::Char, '5', 1 },
                 { "6", KeyAction::Char, '6', 1 },
                 { "7", KeyAction::Char, '7', 1 },
                 { "8", KeyAction::Char, '8', 1 },
                 { "9", KeyAction::Char, '9', 1 },
                 { "0", KeyAction::Char, '0', 1 } });
        AddRow(rows,
               { { "-", KeyAction::Char, '-', 1 },
                 { "/", KeyAction::Char, '/', 1 },
                 { ":", KeyAction::Char, ':', 1 },
                 { ";", KeyAction::Char, ';', 1 },
                 { "(", KeyAction::Char, '(', 1 },
                 { ")", KeyAction::Char, ')', 1 },
                 { "$", KeyAction::Char, '$', 1 },
                 { "&", KeyAction::Char, '&', 1 },
                 { "@", KeyAction::Char, '@', 1 },
                 { "\"", KeyAction::Char, '"', 1 } });
        AddRow(rows,
               { { ".", KeyAction::Char, '.', 1 },
                 { ",", KeyAction::Char, ',', 1 },
                 { "?", KeyAction::Char, '?', 1 },
                 { "!", KeyAction::Char, '!', 1 },
                 { "'", KeyAction::Char, '\'', 1 },
                 { "+", KeyAction::Char, '+', 1 },
                 { "=", KeyAction::Char, '=', 1 },
                 { "_", KeyAction::Char, '_', 1 },
                 { "*", KeyAction::Char, '*', 1 } });
        AddRow(rows,
               { { "#+=", KeyAction::ModeLetters, 0, 1.5f },
                 { "<", KeyAction::Char, '<', 1 },
                 { ">", KeyAction::Char, '>', 1 },
                 { "[", KeyAction::Char, '[', 1 },
                 { "]", KeyAction::Char, ']', 1 },
                 { "{", KeyAction::Char, '{', 1 },
                 { "}", KeyAction::Char, '}', 1 },
                 { "\\", KeyAction::Char, '\\', 1 },
                 { "Bksp", KeyAction::Backspace, 0, 1.5f } });
    }
    AddRow(rows,
           { { symbols ? "ABC" : "?123",
               symbols ? KeyAction::ModeLetters : KeyAction::ModeSymbols, 0,
               1.6f },
             { "Space", KeyAction::Space, 0, 5.0f },
             { "Enter", KeyAction::Enter, 0, 1.6f },
             { "Done", KeyAction::Done, 0, 1.6f } });
}

void RebuildLayout(int surf_w, int surf_h) {
    g_osk.surf_w = surf_w;
    g_osk.surf_h = surf_h;
    g_osk.keys.clear();

    const int panel_h = std::max(180, surf_h * 42 / 100);
    g_osk.panel_y = surf_h - panel_h;
    const int pad = std::max(4, surf_w / 120);
    const int gap = std::max(3, surf_w / 160);

    std::vector<std::vector<KeyDef>> rows;
    BuildKeyDefs(rows, g_osk.symbols, g_osk.shift);

    const int row_count = static_cast<int>(rows.size());
    const int row_h = (panel_h - pad * 2 - gap * (row_count - 1)) / row_count;

    for(int ri = 0; ri < row_count; ++ri) {
        float units = 0.f;
        for(const auto &k : rows[ri])
            units += k.width_units;
        const int row_y = g_osk.panel_y + pad + ri * (row_h + gap);
        const int gaps_w = gap * std::max(0, static_cast<int>(rows[ri].size()) - 1);
        const int inner_w = surf_w - pad * 2 - gaps_w;
        int x = pad;
        float used_units = 0.f;
        int used_px = 0;
        for(size_t ki = 0; ki < rows[ri].size(); ++ki) {
            KeyDef def = rows[ri][ki];
            int kw;
            if(ki + 1 == rows[ri].size()) {
                kw = std::max(8, inner_w - used_px);
            } else {
                used_units += def.width_units;
                const int target =
                    static_cast<int>(used_units / units * inner_w);
                kw = std::max(8, target - used_px);
                used_px = target;
            }

            KeyGeom kg;
            kg.def = def;
            if(def.action == KeyAction::Char && def.output) {
                const char sc =
                    g_osk.symbols ? def.output : ShiftChar(def.output, g_osk.shift);
                kg.def.output = sc;
                kg.label[0] = sc;
                kg.label[1] = 0;
            } else {
                std::strncpy(kg.label, def.label ? def.label : "",
                             sizeof(kg.label) - 1);
                kg.label[sizeof(kg.label) - 1] = 0;
            }
            kg.x = x;
            kg.y = row_y;
            kg.w = kw;
            kg.h = row_h;
            g_osk.keys.push_back(kg);
            x += kw + gap;
        }
    }
    g_osk.dirty = true;
}

int HitTest(int x, int y) {
    if(!g_osk.visible)
        return -1;
    if(y < g_osk.panel_y)
        return -2; // above keyboard (dimmed area)
    for(int i = 0; i < static_cast<int>(g_osk.keys.size()); ++i) {
        const KeyGeom &k = g_osk.keys[i];
        if(x >= k.x && y >= k.y && x < k.x + k.w && y < k.y + k.h)
            return i;
    }
    return -1;
}

tTJSNI_Window *InjectTarget() {
    if(g_osk.target)
        return g_osk.target;
    return TVPMainWindow;
}

void InjectChar(tjs_char ch) {
    tTJSNI_Window *win = InjectTarget();
    if(!win)
        return;
    TVPPostInputEvent(new tTVPOnKeyPressInputEvent(win, ch));
}

void InjectBackspace() {
    tTJSNI_Window *win = InjectTarget();
    if(!win)
        return;
    constexpr tjs_uint vk = 0x08; // VK_BACK
    TVPPostInputEvent(new tTVPOnKeyDownInputEvent(win, vk, 0));
    TVPPostInputEvent(new tTVPOnKeyPressInputEvent(win, 8));
    TVPPostInputEvent(new tTVPOnKeyUpInputEvent(win, vk, 0));
}

void InjectEnter() {
    tTJSNI_Window *win = InjectTarget();
    if(!win)
        return;
    constexpr tjs_uint vk = 0x0D; // VK_RETURN
    TVPPostInputEvent(new tTVPOnKeyDownInputEvent(win, vk, 0));
    TVPPostInputEvent(new tTVPOnKeyPressInputEvent(win, 13));
    TVPPostInputEvent(new tTVPOnKeyUpInputEvent(win, vk, 0));
}

void ActivateKey(int idx) {
    if(idx < 0 || idx >= static_cast<int>(g_osk.keys.size()))
        return;
    const KeyDef &def = g_osk.keys[idx].def;
    switch(def.action) {
        case KeyAction::Char:
            if(def.output)
                InjectChar(static_cast<tjs_char>(
                    static_cast<unsigned char>(def.output)));
            // One-shot shift like phone keyboards.
            if(g_osk.shift && !g_osk.symbols) {
                g_osk.shift = false;
                RebuildLayout(g_osk.surf_w, g_osk.surf_h);
            }
            break;
        case KeyAction::Space:
            InjectChar(TJS_W(' '));
            break;
        case KeyAction::Backspace:
            InjectBackspace();
            break;
        case KeyAction::Enter:
            InjectEnter();
            break;
        case KeyAction::Done:
            TVPHideOnScreenKeyboard();
            break;
        case KeyAction::Shift:
            g_osk.shift = !g_osk.shift;
            RebuildLayout(g_osk.surf_w, g_osk.surf_h);
            break;
        case KeyAction::ModeSymbols:
            g_osk.symbols = true;
            g_osk.shift = false;
            RebuildLayout(g_osk.surf_w, g_osk.surf_h);
            break;
        case KeyAction::ModeLetters:
            g_osk.symbols = false;
            RebuildLayout(g_osk.surf_w, g_osk.surf_h);
            break;
    }
}

void RenderInternal() {
    if(!g_osk.visible)
        return;
    auto &egl = krkr::GetEngineEGLContext();
    if(!egl.IsValid() || !egl.HasSDLWindow())
        return;

    const int surf_w = static_cast<int>(std::max(1u, egl.GetWidth()));
    const int surf_h = static_cast<int>(std::max(1u, egl.GetHeight()));
    if(surf_w != g_osk.surf_w || surf_h != g_osk.surf_h || g_osk.keys.empty())
        RebuildLayout(surf_w, surf_h);

    LoadFont();

    std::vector<uint8_t> pixels(static_cast<size_t>(surf_w) * surf_h * 4, 0);
    // Dim area above keyboard only (leave game mostly visible).
    FillRect(pixels, surf_w, surf_h, 0, 0, surf_w, g_osk.panel_y, 0, 0, 0, 100);
    FillRect(pixels, surf_w, surf_h, 0, g_osk.panel_y, surf_w, surf_h, 28, 30,
             36, 245);

    const int font_px = std::max(14, std::min(26, g_osk.keys.empty()
                                                      ? 18
                                                      : g_osk.keys[0].h * 2 / 5));

    for(int i = 0; i < static_cast<int>(g_osk.keys.size()); ++i) {
        const KeyGeom &k = g_osk.keys[i];
        const bool hot = (i == g_osk.pressed) || (i == g_osk.hover);
        const bool shift_on =
            (k.def.action == KeyAction::Shift && g_osk.shift);
        uint8_t br = 55, bg = 58, bb = 68;
        if(shift_on) {
            br = 70;
            bg = 110;
            bb = 180;
        } else if(hot) {
            br = 80;
            bg = 120;
            bb = 190;
        } else if(k.def.action == KeyAction::Done) {
            br = 50;
            bg = 120;
            bb = 90;
        }
        FillRect(pixels, surf_w, surf_h, k.x, k.y, k.x + k.w, k.y + k.h, br,
                 bg, bb, 255);

        const char *label = k.label[0] ? k.label : (k.def.label ? k.def.label : "");
        const int tw = MeasureAsciiWidth(label, font_px);
        const int tx = k.x + std::max(2, (k.w - tw) / 2);
        const int ty = k.y + k.h - (k.h - font_px) / 2 - 2;
        DrawTextFT(pixels, surf_w, surf_h, tx, ty, label, 235, 235, 240,
                   font_px);
    }

    egl.MakeCurrent();
    if(!InitGl())
        return;

    glViewport(0, 0, surf_w, surf_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glBindTexture(GL_TEXTURE_2D, g_gl.tex);
    if(g_gl.tex_w != surf_w || g_gl.tex_h != surf_h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, surf_w, surf_h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, pixels.data());
        g_gl.tex_w = surf_w;
        g_gl.tex_h = surf_h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, surf_w, surf_h, GL_RGBA,
                        GL_UNSIGNED_BYTE, pixels.data());
    }

    glUseProgram(g_gl.program);
    glUniform1i(g_gl.u_tex, 0);
    glUniform1f(g_gl.u_flipy, 0.f);
    glUniform2f(g_gl.u_uvscale, 1.f, 1.f);
    glBindBuffer(GL_ARRAY_BUFFER, g_gl.vbo);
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
    g_osk.dirty = false;
}

} // namespace

void TVPShowOnScreenKeyboard(tTJSNI_Window *target) {
    g_osk.visible = true;
    g_osk.target = target;
    g_osk.pressed = -1;
    g_osk.hover = -1;
    g_osk.dirty = true;
    auto &egl = krkr::GetEngineEGLContext();
    if(egl.IsValid()) {
        RebuildLayout(static_cast<int>(std::max(1u, egl.GetWidth())),
                      static_cast<int>(std::max(1u, egl.GetHeight())));
    }
    spdlog::info("OnScreenKeyboard: show (target={})",
                 static_cast<const void *>(target));
}

void TVPHideOnScreenKeyboard() {
    if(!g_osk.visible)
        return;
    g_osk.visible = false;
    g_osk.target = nullptr;
    g_osk.pressed = -1;
    g_osk.hover = -1;
    spdlog::info("OnScreenKeyboard: hide");
}

bool TVPIsOnScreenKeyboardActive() { return g_osk.visible; }

bool TVPOnScreenKeyboardHandlePointer(TVPOskPointerType type, double x,
                                      double y, int32_t button) {
    if(!g_osk.visible)
        return false;
    // Only left button / touch.
    if(button != 0 && type != kTVPOskPointerMove)
        return false;

    const int ix = static_cast<int>(x);
    const int iy = static_cast<int>(y);
    const int hit = HitTest(ix, iy);

    if(type == kTVPOskPointerMove) {
        if(hit >= 0 && hit != g_osk.hover) {
            g_osk.hover = hit;
            g_osk.dirty = true;
        } else if(hit < 0 && g_osk.hover >= 0) {
            g_osk.hover = -1;
            g_osk.dirty = true;
        }
        // Consume moves over keyboard / dim area to avoid game hover.
        return hit != -1 || iy >= g_osk.panel_y;
    }

    if(type == kTVPOskPointerDown) {
        if(hit == -2) {
            // Tap above keyboard: keep open, swallow so game is not clicked.
            g_osk.pressed = -1;
            return true;
        }
        if(hit >= 0) {
            g_osk.pressed = hit;
            g_osk.hover = hit;
            g_osk.dirty = true;
            return true;
        }
        // On panel padding: swallow.
        return iy >= g_osk.panel_y;
    }

    if(type == kTVPOskPointerUp) {
        const int pressed = g_osk.pressed;
        g_osk.pressed = -1;
        g_osk.dirty = true;
        if(pressed >= 0 && hit == pressed)
            ActivateKey(pressed);
        return hit != -1 || iy >= g_osk.panel_y || pressed >= 0;
    }

    return false;
}

void TVPOnScreenKeyboardRender() { RenderInternal(); }
