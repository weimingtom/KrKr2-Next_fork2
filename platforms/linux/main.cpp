#include <SDL2/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "engine_api.h"
#include "visual/ogl/krkr_egl_context.h"

namespace {

int32_t GetModifiers() {
    int32_t modifiers = 0;
    const SDL_Keymod keys = SDL_GetModState();
    if (keys & KMOD_SHIFT) modifiers |= 0x01;
    if (keys & KMOD_ALT) modifiers |= 0x02;
    if (keys & KMOD_CTRL) modifiers |= 0x04;

    const uint32_t mouse = SDL_GetMouseState(nullptr, nullptr);
    if (mouse & SDL_BUTTON_LMASK) modifiers |= 0x08;
    if (mouse & SDL_BUTTON_RMASK) modifiers |= 0x10;
    if (mouse & SDL_BUTTON_MMASK) modifiers |= 0x20;
    return modifiers;
}

int32_t ToEngineButton(uint8_t button) {
    switch (button) {
        case SDL_BUTTON_RIGHT: return 1;
        case SDL_BUTTON_MIDDLE: return 2;
        default: return 0;
    }
}

int32_t ToVirtualKey(SDL_Keycode key) {
    if (key >= SDLK_a && key <= SDLK_z) {
        return static_cast<int32_t>('A' + (key - SDLK_a));
    }
    if (key >= SDLK_0 && key <= SDLK_9) {
        return static_cast<int32_t>(key);
    }
    if (key >= SDLK_F1 && key <= SDLK_F12) {
        return 0x70 + static_cast<int32_t>(key - SDLK_F1);
    }
    switch (key) {
        case SDLK_BACKSPACE: return 0x08;
        case SDLK_TAB: return 0x09;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return 0x0D;
        case SDLK_ESCAPE: return 0x1B;
        case SDLK_SPACE: return 0x20;
        case SDLK_PAGEUP: return 0x21;
        case SDLK_PAGEDOWN: return 0x22;
        case SDLK_END: return 0x23;
        case SDLK_HOME: return 0x24;
        case SDLK_LEFT: return 0x25;
        case SDLK_UP: return 0x26;
        case SDLK_RIGHT: return 0x27;
        case SDLK_DOWN: return 0x28;
        case SDLK_INSERT: return 0x2D;
        case SDLK_DELETE: return 0x2E;
        default:
            return key >= 0 && key <= 0xFF ? static_cast<int32_t>(key) : 0;
    }
}

uint32_t DecodeFirstUtf8Codepoint(const char* text) {
    const auto* s = reinterpret_cast<const uint8_t*>(text);
    if (!s || !s[0]) return 0;
    if (s[0] < 0x80) return s[0];
    if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        return ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
    }
    if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        return ((s[0] & 0x0F) << 12) |
               ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    }
    if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        return ((s[0] & 0x07) << 18) |
               ((s[1] & 0x3F) << 12) |
               ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    }
    return 0;
}

void ScalePointer(SDL_Window* window, double& x, double& y) {
    int window_width = 1;
    int window_height = 1;
    int drawable_width = 1;
    int drawable_height = 1;
    SDL_GetWindowSize(window, &window_width, &window_height);
    SDL_GL_GetDrawableSize(window, &drawable_width, &drawable_height);
    x *= static_cast<double>(drawable_width) / std::max(window_width, 1);
    y *= static_cast<double>(drawable_height) / std::max(window_height, 1);
}

bool SendInput(engine_handle_t engine, const engine_input_event_t& input) {
    const engine_result_t result = engine_send_input(engine, &input);
    if (result != ENGINE_RESULT_OK) {
        std::fprintf(stderr, "engine_send_input failed: %s\n",
                     engine_get_last_error(engine));
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: %s <game-directory-or-archive>\n", argv[0]);
        return 2;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    // Fullscreen at the desktop resolution. Game layers keep their native
    // size (e.g. 1280x720); UpdateDrawBuffer letterboxes onto this surface.
    int win_w = 1280;
    int win_h = 720;
    SDL_DisplayMode desktop{};
    if (SDL_GetDesktopDisplayMode(0, &desktop) == 0 && desktop.w > 0 &&
        desktop.h > 0) {
        win_w = desktop.w;
        win_h = desktop.h;
    }
    SDL_Window* window = SDL_CreateWindow(
        "KrKr2 Next", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, win_w,
        win_h,
        SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP |
            SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    if (!gl_context) {
        std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n",
                     SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    int drawable_width = 0;
    int drawable_height = 0;
    SDL_GL_GetDrawableSize(window, &drawable_width, &drawable_height);
    krkr::SetEngineSDLHostContext(window, gl_context,
                                  static_cast<uint32_t>(drawable_width),
                                  static_cast<uint32_t>(drawable_height));

    engine_create_desc_t create_desc{};
    create_desc.struct_size = sizeof(create_desc);
    create_desc.api_version = ENGINE_API_VERSION;

    engine_handle_t engine = nullptr;
    engine_result_t result = engine_create(&create_desc, &engine);
    if (result == ENGINE_RESULT_OK) {
        result = engine_set_surface_size(
            engine, static_cast<uint32_t>(drawable_width),
            static_cast<uint32_t>(drawable_height));
    }
    if (result == ENGINE_RESULT_OK) {
        result = engine_open_game(engine, argv[1], nullptr);
    }
    if (result != ENGINE_RESULT_OK) {
        std::fprintf(stderr, "Engine startup failed: %s\n",
                     engine_get_last_error(engine));
        engine_destroy(engine);
        krkr::SetEngineSDLHostContext(nullptr, nullptr, 0, 0);
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_StartTextInput();
    bool running = true;
    uint64_t previous_ticks = SDL_GetTicks64();
    while (running) {
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            engine_input_event_t input{};
            input.struct_size = sizeof(input);
            input.timestamp_micros =
                static_cast<uint64_t>(event.common.timestamp) * 1000u;
            input.modifiers = GetModifiers();

            switch (event.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_WINDOWEVENT:
                    if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                        event.window.event == SDL_WINDOWEVENT_RESIZED) {
                        SDL_GL_GetDrawableSize(window, &drawable_width,
                                               &drawable_height);
                        if (drawable_width > 0 && drawable_height > 0) {
                            engine_set_surface_size(
                                engine, static_cast<uint32_t>(drawable_width),
                                static_cast<uint32_t>(drawable_height));
                        }
                    }
                    break;
                case SDL_MOUSEBUTTONDOWN:
                case SDL_MOUSEBUTTONUP:
                    input.type = event.type == SDL_MOUSEBUTTONDOWN
                        ? ENGINE_INPUT_EVENT_POINTER_DOWN
                        : ENGINE_INPUT_EVENT_POINTER_UP;
                    input.x = event.button.x;
                    input.y = event.button.y;
                    ScalePointer(window, input.x, input.y);
                    input.pointer_id = 0;
                    input.button = ToEngineButton(event.button.button);
                    SendInput(engine, input);
                    break;
                case SDL_MOUSEMOTION:
                    input.type = ENGINE_INPUT_EVENT_POINTER_MOVE;
                    input.x = event.motion.x;
                    input.y = event.motion.y;
                    ScalePointer(window, input.x, input.y);
                    input.pointer_id = 0;
                    SendInput(engine, input);
                    break;
                case SDL_MOUSEWHEEL: {
                    int mouse_x = 0;
                    int mouse_y = 0;
                    SDL_GetMouseState(&mouse_x, &mouse_y);
                    input.type = ENGINE_INPUT_EVENT_POINTER_SCROLL;
                    input.x = mouse_x;
                    input.y = mouse_y;
                    ScalePointer(window, input.x, input.y);
                    input.delta_x = event.wheel.preciseX;
                    input.delta_y = event.wheel.preciseY;
                    SendInput(engine, input);
                    break;
                }
                case SDL_KEYDOWN:
                case SDL_KEYUP:
                    input.type = event.type == SDL_KEYDOWN
                        ? ENGINE_INPUT_EVENT_KEY_DOWN
                        : ENGINE_INPUT_EVENT_KEY_UP;
                    input.key_code = ToVirtualKey(event.key.keysym.sym);
                    if (input.key_code != 0) SendInput(engine, input);
                    break;
                case SDL_TEXTINPUT:
                    input.type = ENGINE_INPUT_EVENT_TEXT_INPUT;
                    input.unicode_codepoint =
                        DecodeFirstUtf8Codepoint(event.text.text);
                    if (input.unicode_codepoint != 0) SendInput(engine, input);
                    break;
                case SDL_FINGERDOWN:
                case SDL_FINGERMOTION:
                case SDL_FINGERUP: {
                    int window_width = 0;
                    int window_height = 0;
                    SDL_GetWindowSize(window, &window_width, &window_height);
                    input.type = event.type == SDL_FINGERDOWN
                        ? ENGINE_INPUT_EVENT_POINTER_DOWN
                        : event.type == SDL_FINGERUP
                            ? ENGINE_INPUT_EVENT_POINTER_UP
                            : ENGINE_INPUT_EVENT_POINTER_MOVE;
                    input.x = event.tfinger.x * window_width;
                    input.y = event.tfinger.y * window_height;
                    ScalePointer(window, input.x, input.y);
                    input.pointer_id =
                        static_cast<int32_t>(event.tfinger.fingerId);
                    input.button = 0;
                    SendInput(engine, input);
                    break;
                }
                default:
                    break;
            }
        }

        const uint64_t current_ticks = SDL_GetTicks64();
        const uint32_t delta_ms = static_cast<uint32_t>(
            std::min<uint64_t>(current_ticks - previous_ticks, 100));
        previous_ticks = current_ticks;
        result = engine_tick(engine, delta_ms);
        if (result != ENGINE_RESULT_OK) {
            std::fprintf(stderr, "engine_tick stopped: %s\n",
                         engine_get_last_error(engine));
            running = false;
        }
        SDL_Delay(1);
    }

    SDL_StopTextInput();
    engine_destroy(engine);
    krkr::GetEngineEGLContext().Destroy();
    krkr::SetEngineSDLHostContext(nullptr, nullptr, 0, 0);
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}