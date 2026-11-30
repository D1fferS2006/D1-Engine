#include "d1/platform/window.h"

#include "d1/platform/input.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <cstdio>

namespace d1 {

namespace {

// SDL's scancodes are physical key positions, which is what a movement binding
// wants: Key::W is the key where W sits on a US layout, and stays that key on
// a French one. A key this engine does not name maps to Unknown and is ignored.
Key key_from_scancode(SDL_Scancode scancode) {
    switch (scancode) {
        case SDL_SCANCODE_A           : return Key::A;
        case SDL_SCANCODE_B           : return Key::B;
        case SDL_SCANCODE_C           : return Key::C;
        case SDL_SCANCODE_D           : return Key::D;
        case SDL_SCANCODE_E           : return Key::E;
        case SDL_SCANCODE_F           : return Key::F;
        case SDL_SCANCODE_G           : return Key::G;
        case SDL_SCANCODE_H           : return Key::H;
        case SDL_SCANCODE_I           : return Key::I;
        case SDL_SCANCODE_J           : return Key::J;
        case SDL_SCANCODE_K           : return Key::K;
        case SDL_SCANCODE_L           : return Key::L;
        case SDL_SCANCODE_M           : return Key::M;
        case SDL_SCANCODE_N           : return Key::N;
        case SDL_SCANCODE_O           : return Key::O;
        case SDL_SCANCODE_P           : return Key::P;
        case SDL_SCANCODE_Q           : return Key::Q;
        case SDL_SCANCODE_R           : return Key::R;
        case SDL_SCANCODE_S           : return Key::S;
        case SDL_SCANCODE_T           : return Key::T;
        case SDL_SCANCODE_U           : return Key::U;
        case SDL_SCANCODE_V           : return Key::V;
        case SDL_SCANCODE_W           : return Key::W;
        case SDL_SCANCODE_X           : return Key::X;
        case SDL_SCANCODE_Y           : return Key::Y;
        case SDL_SCANCODE_Z           : return Key::Z;
        case SDL_SCANCODE_0           : return Key::Num0;
        case SDL_SCANCODE_1           : return Key::Num1;
        case SDL_SCANCODE_2           : return Key::Num2;
        case SDL_SCANCODE_3           : return Key::Num3;
        case SDL_SCANCODE_4           : return Key::Num4;
        case SDL_SCANCODE_5           : return Key::Num5;
        case SDL_SCANCODE_6           : return Key::Num6;
        case SDL_SCANCODE_7           : return Key::Num7;
        case SDL_SCANCODE_8           : return Key::Num8;
        case SDL_SCANCODE_9           : return Key::Num9;
        case SDL_SCANCODE_F1          : return Key::F1;
        case SDL_SCANCODE_F2          : return Key::F2;
        case SDL_SCANCODE_F3          : return Key::F3;
        case SDL_SCANCODE_F4          : return Key::F4;
        case SDL_SCANCODE_F5          : return Key::F5;
        case SDL_SCANCODE_F6          : return Key::F6;
        case SDL_SCANCODE_F7          : return Key::F7;
        case SDL_SCANCODE_F8          : return Key::F8;
        case SDL_SCANCODE_F9          : return Key::F9;
        case SDL_SCANCODE_F10         : return Key::F10;
        case SDL_SCANCODE_F11         : return Key::F11;
        case SDL_SCANCODE_F12         : return Key::F12;
        case SDL_SCANCODE_LEFT        : return Key::Left;
        case SDL_SCANCODE_RIGHT       : return Key::Right;
        case SDL_SCANCODE_UP          : return Key::Up;
        case SDL_SCANCODE_DOWN        : return Key::Down;
        case SDL_SCANCODE_SPACE       : return Key::Space;
        case SDL_SCANCODE_RETURN      : return Key::Enter;
        case SDL_SCANCODE_ESCAPE      : return Key::Escape;
        case SDL_SCANCODE_TAB         : return Key::Tab;
        case SDL_SCANCODE_BACKSPACE   : return Key::Backspace;
        case SDL_SCANCODE_DELETE      : return Key::Delete;
        case SDL_SCANCODE_INSERT      : return Key::Insert;
        case SDL_SCANCODE_HOME        : return Key::Home;
        case SDL_SCANCODE_END         : return Key::End;
        case SDL_SCANCODE_PAGEUP      : return Key::PageUp;
        case SDL_SCANCODE_PAGEDOWN    : return Key::PageDown;
        case SDL_SCANCODE_LSHIFT      : return Key::LeftShift;
        case SDL_SCANCODE_RSHIFT      : return Key::RightShift;
        case SDL_SCANCODE_LCTRL       : return Key::LeftCtrl;
        case SDL_SCANCODE_RCTRL       : return Key::RightCtrl;
        case SDL_SCANCODE_LALT        : return Key::LeftAlt;
        case SDL_SCANCODE_RALT        : return Key::RightAlt;
        case SDL_SCANCODE_MINUS       : return Key::Minus;
        case SDL_SCANCODE_EQUALS      : return Key::Equals;
        case SDL_SCANCODE_LEFTBRACKET : return Key::LeftBracket;
        case SDL_SCANCODE_RIGHTBRACKET: return Key::RightBracket;
        case SDL_SCANCODE_SEMICOLON   : return Key::Semicolon;
        case SDL_SCANCODE_APOSTROPHE  : return Key::Apostrophe;
        case SDL_SCANCODE_COMMA       : return Key::Comma;
        case SDL_SCANCODE_PERIOD      : return Key::Period;
        case SDL_SCANCODE_SLASH       : return Key::Slash;
        case SDL_SCANCODE_BACKSLASH   : return Key::Backslash;
        case SDL_SCANCODE_GRAVE       : return Key::Grave;
        case SDL_SCANCODE_CAPSLOCK    : return Key::CapsLock;
        default: return Key::Unknown;
    }
}

MouseButton mouse_button_from_sdl(Uint8 button) {
    switch (button) {
        case SDL_BUTTON_LEFT:   return MouseButton::Left;
        case SDL_BUTTON_RIGHT:  return MouseButton::Right;
        case SDL_BUTTON_MIDDLE: return MouseButton::Middle;
        case SDL_BUTTON_X1:     return MouseButton::X1;
        default:                return MouseButton::X2;
    }
}

// SDL names these by position rather than by letter, so a binding to A is the
// bottom face button on an Xbox pad and Cross on a PlayStation one.
GamepadButton gamepad_button_from_sdl(Uint8 button) {
    switch (static_cast<SDL_GamepadButton>(button)) {
        case SDL_GAMEPAD_BUTTON_SOUTH         : return GamepadButton::A;
        case SDL_GAMEPAD_BUTTON_EAST          : return GamepadButton::B;
        case SDL_GAMEPAD_BUTTON_WEST          : return GamepadButton::X;
        case SDL_GAMEPAD_BUTTON_NORTH         : return GamepadButton::Y;
        case SDL_GAMEPAD_BUTTON_BACK          : return GamepadButton::Back;
        case SDL_GAMEPAD_BUTTON_GUIDE         : return GamepadButton::Guide;
        case SDL_GAMEPAD_BUTTON_START         : return GamepadButton::Start;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK    : return GamepadButton::LeftStick;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK   : return GamepadButton::RightStick;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER : return GamepadButton::LeftShoulder;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return GamepadButton::RightShoulder;
        case SDL_GAMEPAD_BUTTON_DPAD_UP       : return GamepadButton::DPadUp;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN     : return GamepadButton::DPadDown;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT     : return GamepadButton::DPadLeft;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT    : return GamepadButton::DPadRight;
        default: return GamepadButton::Count;  // one we do not name
    }
}

GamepadAxis gamepad_axis_from_sdl(Uint8 axis) {
    switch (static_cast<SDL_GamepadAxis>(axis)) {
        case SDL_GAMEPAD_AXIS_LEFTX        : return GamepadAxis::LeftX;
        case SDL_GAMEPAD_AXIS_LEFTY        : return GamepadAxis::LeftY;
        case SDL_GAMEPAD_AXIS_RIGHTX       : return GamepadAxis::RightX;
        case SDL_GAMEPAD_AXIS_RIGHTY       : return GamepadAxis::RightY;
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER : return GamepadAxis::LeftTrigger;
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return GamepadAxis::RightTrigger;
        default: return GamepadAxis::Count;
    }
}

}  // namespace

Window::Window(const WindowDesc& desc) {
    // Gamepads are part of the same init: SDL delivers their hotplug events
    // through the same queue this window pumps.
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "[d1] SDL_Init failed: %s\n", SDL_GetError());
        return;
    }

    // These must be set *before* the window is created: SDL bakes them into
    // the pixel format it asks the driver for. Setting them afterwards does
    // nothing, silently.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    if (desc.gl_debug) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
    }

    window_ = SDL_CreateWindow(desc.title, desc.width, desc.height,
                               SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window_) {
        std::fprintf(stderr, "[d1] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return;
    }

    gl_context_ = SDL_GL_CreateContext(window_);
    if (!gl_context_) {
        std::fprintf(stderr, "[d1] no OpenGL 4.6 core context: %s\n", SDL_GetError());
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        return;
    }

    // Until this line returns, every gl* symbol is a null pointer. glad asks
    // SDL for the driver's real function addresses and fills them in.
    if (gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress)) == 0) {
        std::fprintf(stderr, "[d1] gladLoadGL failed\n");
        SDL_GL_DestroyContext(gl_context_);
        gl_context_ = nullptr;
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        return;
    }

    SDL_GL_SetSwapInterval(desc.vsync ? 1 : 0);
    close_on_escape_ = desc.close_on_escape;

    // Pixels, not screen units. On a scaled display the two differ, and the
    // GPU only ever cares about pixels.
    SDL_GetWindowSizeInPixels(window_, &width_, &height_);
}

Window::~Window() {
    if (gl_context_) SDL_GL_DestroyContext(gl_context_);
    if (window_)     SDL_DestroyWindow(window_);
    // One window per program for now. When that stops being true, SDL's
    // init/quit pair moves somewhere that outlives any single window.
    SDL_Quit();
}

void Window::poll_events() { pump(nullptr); }

void Window::poll_events(Input& input) { pump(&input); }

void Window::set_event_hook(EventHook hook, void* user) {
    event_hook_      = hook;
    event_hook_user_ = user;
}

void Window::pump(Input* input) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        // The listener sees the event first and unconditionally. It is not
        // allowed to swallow one: deciding whether the game should also act on
        // a click belongs to the game, which asks the debug UI afterwards
        // whether it wanted the mouse. A hook that could eat events would make
        // that decision invisibly and in the wrong place.
        if (event_hook_ != nullptr) event_hook_(event_hook_user_, &e);

        switch (e.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                should_close_ = true;
                break;

            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                width_  = e.window.data1;
                height_ = e.window.data2;
                break;

            // ---- keyboard ----
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: {
                if (e.type == SDL_EVENT_KEY_DOWN && close_on_escape_ &&
                    e.key.scancode == SDL_SCANCODE_ESCAPE) {
                    should_close_ = true;
                }
                // Key repeat is the operating system inventing extra presses
                // for a held key. Useful for typing, wrong for everything
                // else, and Input::text() is where typing comes from.
                if (input != nullptr && !e.key.repeat) {
                    const Key key = key_from_scancode(e.key.scancode);
                    if (key != Key::Unknown) {
                        input->set_key(key, e.type == SDL_EVENT_KEY_DOWN);
                    }
                }
                break;
            }

            case SDL_EVENT_TEXT_INPUT:
                if (input != nullptr) input->add_text(e.text.text);
                break;

            // ---- mouse ----
            case SDL_EVENT_MOUSE_MOTION:
                if (input != nullptr) {
                    input->set_mouse_position({ e.motion.x, e.motion.y });
                    input->add_mouse_delta({ e.motion.xrel, e.motion.yrel });
                }
                break;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (input != nullptr) {
                    input->set_mouse_button(mouse_button_from_sdl(e.button.button),
                                            e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                }
                break;

            case SDL_EVENT_MOUSE_WHEEL:
                if (input != nullptr) input->add_wheel(e.wheel.y);
                break;

            // ---- gamepad ----
            case SDL_EVENT_GAMEPAD_ADDED:
                if (input != nullptr) input->open_gamepad(e.gdevice.which);
                break;

            case SDL_EVENT_GAMEPAD_REMOVED:
                if (input != nullptr) input->close_gamepad(e.gdevice.which);
                break;

            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if (input != nullptr) {
                    const int slot = input->gamepad_slot(e.gbutton.which);
                    const GamepadButton button = gamepad_button_from_sdl(e.gbutton.button);
                    if (slot >= 0 && button != GamepadButton::Count) {
                        input->set_gamepad_button(slot, button,
                                                  e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
                    }
                }
                break;

            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (input != nullptr) {
                    const int slot = input->gamepad_slot(e.gaxis.which);
                    const GamepadAxis axis = gamepad_axis_from_sdl(e.gaxis.axis);
                    if (slot >= 0 && axis != GamepadAxis::Count) {
                        // SDL reports -32768..32767; triggers use 0..32767.
                        input->set_gamepad_axis(slot, axis,
                                                static_cast<float>(e.gaxis.value) / 32767.0f);
                    }
                }
                break;

            default:
                break;
        }
    }
}

void Window::set_mouse_captured(bool captured) {
    if (window_ == nullptr) return;
    SDL_SetWindowRelativeMouseMode(window_, captured);
    mouse_captured_ = captured;
}

void Window::set_text_input(bool enabled) {
    if (window_ == nullptr) return;
    if (enabled) {
        SDL_StartTextInput(window_);
    } else {
        SDL_StopTextInput(window_);
    }
    text_input_ = enabled;
}

void Window::swap() {
    SDL_GL_SwapWindow(window_);
}

}  // namespace d1
