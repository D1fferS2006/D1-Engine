#include "d1/platform/input.h"

#include "d1/core/log.h"
#include "d1/math/scalar.h"

#include <SDL3/SDL.h>

#include <cmath>

namespace d1 {
namespace {

size_t index_of(Key key) { return static_cast<size_t>(key); }
size_t index_of(MouseButton button) { return static_cast<size_t>(button); }
size_t index_of(GamepadButton button) { return static_cast<size_t>(button); }
size_t index_of(GamepadAxis axis) { return static_cast<size_t>(axis); }

bool valid_pad(int pad) { return pad >= 0 && pad < max_gamepads; }

}  // namespace

// --------------------------------------------------------------- deadzone

Vec2 apply_deadzone(Vec2 stick, float deadzone) {
    const float magnitude = length(stick);

    // Inside the dead circle, and also the degenerate case: a deadzone of 1 or
    // more would divide by zero below, and a stick that can never register is
    // what the caller asked for anyway.
    if (magnitude <= deadzone || deadzone >= 1.0f) return { 0.0f, 0.0f };

    // Rescale the remaining range back to 0..1, so crossing the edge of the
    // deadzone starts from nothing rather than jumping straight to `deadzone`.
    const float rescaled = (magnitude - deadzone) / (1.0f - deadzone);

    // A stick pushed into a corner can read longer than 1; clamping here keeps
    // "fully pushed" meaning the same thing in every direction.
    return stick * (min(rescaled, 1.0f) / magnitude);
}

// ------------------------------------------------------------------ Input

Input::~Input() {
    for (Gamepad& pad : pads_) {
        if (pad.handle != nullptr) SDL_CloseGamepad(static_cast<SDL_Gamepad*>(pad.handle));
    }
}

void Input::begin_frame() {
    keys_previous_  = keys_;
    mouse_previous_ = mouse_;
    for (Gamepad& pad : pads_) pad.previous = pad.buttons;

    // Per-frame values, not state: nothing reports them if they are not asked
    // for this frame, so they start empty every time.
    mouse_delta_ = { 0.0f, 0.0f };
    wheel_       = 0.0f;
    text_.clear();
}

// ---- keyboard ----

bool Input::down(Key key) const { return keys_[index_of(key)]; }

bool Input::pressed(Key key) const {
    return keys_[index_of(key)] && !keys_previous_[index_of(key)];
}

bool Input::released(Key key) const {
    return !keys_[index_of(key)] && keys_previous_[index_of(key)];
}

bool Input::any_key_pressed() const {
    for (size_t i = 1; i < key_count; ++i) {  // 1: skip Key::Unknown
        if (keys_[i] && !keys_previous_[i]) return true;
    }
    return false;
}

void Input::set_key(Key key, bool is_down) { keys_[index_of(key)] = is_down; }

// ---- mouse ----

bool Input::down(MouseButton button) const { return mouse_[index_of(button)]; }

bool Input::pressed(MouseButton button) const {
    return mouse_[index_of(button)] && !mouse_previous_[index_of(button)];
}

bool Input::released(MouseButton button) const {
    return !mouse_[index_of(button)] && mouse_previous_[index_of(button)];
}

void Input::set_mouse_button(MouseButton button, bool is_down) {
    mouse_[index_of(button)] = is_down;
}

void Input::set_mouse_position(Vec2 position) { mouse_position_ = position; }

// Accumulated rather than assigned: SDL can deliver several motion events in
// one frame, and a frame's delta is all of them, not the last one.
void Input::add_mouse_delta(Vec2 delta) { mouse_delta_ = mouse_delta_ + delta; }

void Input::add_wheel(float notches) { wheel_ += notches; }

void Input::add_text(const char* utf8) {
    if (utf8 != nullptr) text_ += utf8;
}

// ---- gamepad ----

int Input::gamepad_slot(unsigned sdl_joystick_id) const {
    for (int i = 0; i < max_gamepads; ++i) {
        if (pads_[static_cast<size_t>(i)].connected &&
            pads_[static_cast<size_t>(i)].joystick_id == sdl_joystick_id) {
            return i;
        }
    }
    return -1;
}

bool Input::gamepad_connected(int pad) const {
    return valid_pad(pad) && pads_[static_cast<size_t>(pad)].connected;
}

int Input::gamepad_count() const {
    int count = 0;
    for (const Gamepad& pad : pads_) {
        if (pad.connected) ++count;
    }
    return count;
}

const char* Input::gamepad_name(int pad) const {
    if (!gamepad_connected(pad)) return "";
    return pads_[static_cast<size_t>(pad)].name.c_str();
}

bool Input::down(GamepadButton button, int pad) const {
    if (!gamepad_connected(pad)) return false;
    return pads_[static_cast<size_t>(pad)].buttons[index_of(button)];
}

bool Input::pressed(GamepadButton button, int pad) const {
    if (!gamepad_connected(pad)) return false;
    const Gamepad& p = pads_[static_cast<size_t>(pad)];
    return p.buttons[index_of(button)] && !p.previous[index_of(button)];
}

bool Input::released(GamepadButton button, int pad) const {
    if (!gamepad_connected(pad)) return false;
    const Gamepad& p = pads_[static_cast<size_t>(pad)];
    return !p.buttons[index_of(button)] && p.previous[index_of(button)];
}

float Input::axis(GamepadAxis a, int pad) const {
    if (!gamepad_connected(pad)) return 0.0f;
    return pads_[static_cast<size_t>(pad)].axes[index_of(a)];
}

Vec2 Input::left_stick(int pad, float deadzone) const {
    // SDL's Y grows downward; everything else here has Y growing up.
    return apply_deadzone({ axis(GamepadAxis::LeftX, pad), -axis(GamepadAxis::LeftY, pad) },
                          deadzone);
}

Vec2 Input::right_stick(int pad, float deadzone) const {
    return apply_deadzone({ axis(GamepadAxis::RightX, pad), -axis(GamepadAxis::RightY, pad) },
                          deadzone);
}

void Input::set_gamepad_button(int pad, GamepadButton button, bool is_down) {
    if (!valid_pad(pad)) return;
    pads_[static_cast<size_t>(pad)].buttons[index_of(button)] = is_down;
}

void Input::set_gamepad_axis(int pad, GamepadAxis a, float value) {
    if (!valid_pad(pad)) return;
    pads_[static_cast<size_t>(pad)].axes[index_of(a)] = value;
}

void Input::rumble(float low_frequency, float high_frequency, float seconds, int pad) {
    if (!gamepad_connected(pad)) return;

    SDL_Gamepad* handle = static_cast<SDL_Gamepad*>(pads_[static_cast<size_t>(pad)].handle);
    if (handle == nullptr) return;

    // SDL takes 16-bit strengths and milliseconds.
    const Uint16 low  = static_cast<Uint16>(saturate(low_frequency) * 65535.0f);
    const Uint16 high = static_cast<Uint16>(saturate(high_frequency) * 65535.0f);
    SDL_RumbleGamepad(handle, low, high, static_cast<Uint32>(max(seconds, 0.0f) * 1000.0f));
}

void Input::open_gamepad(unsigned sdl_joystick_id) {
    if (gamepad_slot(sdl_joystick_id) >= 0) return;  // already have it

    for (Gamepad& pad : pads_) {
        if (pad.connected) continue;

        SDL_Gamepad* handle = SDL_OpenGamepad(static_cast<SDL_JoystickID>(sdl_joystick_id));
        if (handle == nullptr) {
            log_warn("could not open gamepad {}: {}", sdl_joystick_id, SDL_GetError());
            return;
        }

        const char* name = SDL_GetGamepadName(handle);
        pad.handle       = handle;
        pad.joystick_id  = sdl_joystick_id;
        pad.connected    = true;
        pad.name         = name != nullptr ? name : "gamepad";
        pad.buttons      = {};
        pad.previous     = {};
        pad.axes         = {};

        log_info("gamepad connected: {}", pad.name);
        return;
    }

    log_warn("a gamepad was connected but all {} slots are full", max_gamepads);
}

void Input::close_gamepad(unsigned sdl_joystick_id) {
    const int slot = gamepad_slot(sdl_joystick_id);
    if (slot < 0) return;

    Gamepad& pad = pads_[static_cast<size_t>(slot)];
    if (pad.handle != nullptr) SDL_CloseGamepad(static_cast<SDL_Gamepad*>(pad.handle));

    log_info("gamepad disconnected: {}", pad.name);

    // Cleared rather than left holding the last state, so a button that was
    // held as the cable came out does not stay down forever.
    pad = Gamepad{};
}

}  // namespace d1
