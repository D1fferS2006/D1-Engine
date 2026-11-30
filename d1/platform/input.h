// d1/platform/input.h
//
// What it does: remembers what the keyboard, mouse and gamepads are doing, and
// what they were doing last frame — which is what makes "is this key down" and
// "was this key *just* pressed" two different questions.
//
// Why it exists: a game asks three things about every button, and only one of
// them is state. Down is state; pressed and released are *edges*, and an edge
// only exists relative to a previous frame. Working that out at each call site
// means every call site keeps its own copy of last frame, and they drift.
//
// Why the state is fed in rather than read out: nothing in this file talks to
// SDL. Window translates SDL's events into the set_* calls below, and Input is
// then a plain container of arrays with no operating system in it — which is
// why its edge detection and its stick deadzones can be tested without a window
// or a driver. The only exception is rumble, which needs SDL's handle for the
// pad, so it lives in the .cpp.
//
// The one rule for using it: **call begin_frame() once per frame, before the
// events are pumped.** That is what moves this frame's state to last frame's.
// Miss it and pressed() is true for as long as the key is held.
//
//     while (!window.should_close()) {
//         input.begin_frame();
//         window.poll_events(input);
//         if (input.pressed(d1::Key::Space)) jump();
//     }
//
// How it connects: ActionMap sits on top and gives the bindings names, so the
// game asks for "jump" instead of for a key. Window is what feeds this.

#pragma once

#include "d1/math/vec.h"

#include <array>
#include <cstddef>
#include <string>

namespace d1 {

// A practical subset rather than every key on every layout. These are physical
// positions, not letters: Key::W is the key where W sits on a US keyboard, and
// stays that key on a French one, which is what a movement binding wants.
enum class Key {
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Left, Right, Up, Down,
    Space, Enter, Escape, Tab, Backspace, Delete, Insert,
    Home, End, PageUp, PageDown,
    LeftShift, RightShift, LeftCtrl, RightCtrl, LeftAlt, RightAlt,
    Minus, Equals, LeftBracket, RightBracket, Semicolon, Apostrophe,
    Comma, Period, Slash, Backslash, Grave, CapsLock,
    Count,
};

enum class MouseButton { Left, Right, Middle, X1, X2, Count };

// The names are the Xbox layout because that is what the API everyone uses is
// named after. On a PlayStation pad A is Cross and B is Circle; SDL maps them
// by position, so a binding to A is the bottom button on both.
enum class GamepadButton {
    A, B, X, Y,
    Back, Guide, Start,
    LeftStick, RightStick,
    LeftShoulder, RightShoulder,
    DPadUp, DPadDown, DPadLeft, DPadRight,
    Count,
};

enum class GamepadAxis {
    LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger,
    Count,
};

inline constexpr int max_gamepads = 4;

// Sticks do not rest at exactly zero — a worn pad can read a few percent off
// centre — so a small radius around the middle is treated as no input at all.
//
// Radially, not per axis: a square deadzone lets a stick pushed diagonally
// register while the same stick pushed straight up does not, which feels like
// the pad is broken. This takes the *length* of the stick vector, drops it if
// it is inside the deadzone, and rescales what is left so the value still runs
// from 0 to 1 across the remaining range rather than jumping to the deadzone
// value the moment it is crossed.
//
// Pure arithmetic, so it is tested directly.
Vec2 apply_deadzone(Vec2 stick, float deadzone);

class Input {
public:
    Input() = default;
    ~Input();

    Input(const Input&)            = delete;
    Input& operator=(const Input&) = delete;

    // Once per frame, before events are pumped. Moves this frame to last frame
    // and clears the per-frame values — mouse delta, wheel, typed text.
    void begin_frame();

    // ---- keyboard ----
    bool down(Key key) const;
    bool pressed(Key key) const;   // went down this frame
    bool released(Key key) const;  // came up this frame

    bool any_key_pressed() const;

    // ---- mouse ----
    bool down(MouseButton button) const;
    bool pressed(MouseButton button) const;
    bool released(MouseButton button) const;

    Vec2  mouse_position() const { return mouse_position_; }  // pixels, from the top-left
    Vec2  mouse_delta() const { return mouse_delta_; }        // pixels moved this frame
    float wheel() const { return wheel_; }                    // notches this frame, up is positive

    // ---- gamepad ----
    bool gamepad_connected(int pad = 0) const;
    int  gamepad_count() const;
    const char* gamepad_name(int pad = 0) const;

    bool down(GamepadButton button, int pad = 0) const;
    bool pressed(GamepadButton button, int pad = 0) const;
    bool released(GamepadButton button, int pad = 0) const;

    // Raw, -1..1 for sticks and 0..1 for triggers, with no deadzone applied.
    float axis(GamepadAxis axis, int pad = 0) const;

    // Deadzoned, and with Y already flipped so that up is +1 — SDL reports
    // sticks with Y growing downward, and every other part of this engine has
    // Y growing up.
    Vec2 left_stick(int pad = 0, float deadzone = 0.18f) const;
    Vec2 right_stick(int pad = 0, float deadzone = 0.18f) const;

    // Both motors, 0..1, for `seconds`. Does nothing on a pad without them.
    void rumble(float low_frequency, float high_frequency, float seconds, int pad = 0);

    // ---- text ----
    // What was typed this frame, as UTF-8. Empty unless text input is on.
    const std::string& text() const { return text_; }

    // ---- fed in by the event pump ----
    //
    // Public because that is what they are for: Window calls these as it
    // translates SDL events. They are also how a test drives this class
    // without a window, which is the reason the SDL translation lives
    // elsewhere rather than here.
    void set_key(Key key, bool is_down);
    void set_mouse_button(MouseButton button, bool is_down);
    void set_mouse_position(Vec2 position);
    void add_mouse_delta(Vec2 delta);
    void add_wheel(float notches);
    void add_text(const char* utf8);

    void set_gamepad_button(int pad, GamepadButton button, bool is_down);
    void set_gamepad_axis(int pad, GamepadAxis axis, float value);

    // Hotplug. `sdl_joystick_id` is SDL's id for the device; open_gamepad is
    // the one place in this class that touches SDL, and it is in the .cpp.
    void open_gamepad(unsigned sdl_joystick_id);
    void close_gamepad(unsigned sdl_joystick_id);

    // Which slot a device id landed in, or -1. Used by the event pump to route
    // button and axis events to the right pad.
    int gamepad_slot(unsigned sdl_joystick_id) const;

private:
    static constexpr size_t key_count    = static_cast<size_t>(Key::Count);
    static constexpr size_t mouse_count  = static_cast<size_t>(MouseButton::Count);
    static constexpr size_t button_count = static_cast<size_t>(GamepadButton::Count);
    static constexpr size_t axis_count   = static_cast<size_t>(GamepadAxis::Count);

    struct Gamepad {
        void*       handle       = nullptr;  // an SDL_Gamepad*, kept opaque here
        unsigned    joystick_id  = 0;
        bool        connected    = false;
        std::string name;
        std::array<bool, button_count>  buttons{};
        std::array<bool, button_count>  previous{};
        std::array<float, axis_count>   axes{};
    };

    std::array<bool, key_count> keys_{};
    std::array<bool, key_count> keys_previous_{};

    std::array<bool, mouse_count> mouse_{};
    std::array<bool, mouse_count> mouse_previous_{};

    Vec2  mouse_position_{ 0.0f, 0.0f };
    Vec2  mouse_delta_{ 0.0f, 0.0f };
    float wheel_ = 0.0f;

    std::array<Gamepad, max_gamepads> pads_{};

    std::string text_;
};

}  // namespace d1
