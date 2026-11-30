// d1/platform/action_map.h
//
// What it does: puts a name in front of the hardware. The game asks whether
// "jump" happened; this knows that jump is Space, or the pad's A button, or
// both, and that "move" is WASD on a keyboard and the left stick on a pad.
//
// Why it exists: without it, every place that reads input names a specific key,
// and three things become impossible at once — rebinding, because the key is
// written into the gameplay code; gamepad support, because every site has to
// ask about both devices; and reading the code, because `if (input.down(Key::E))`
// says nothing about what E does.
//
// It also settles how two devices combine. A binding is a *list*: "jump" can be
// Space and gamepad A at the same time, and it is down if any of them is. An
// axis is the same idea with a number — "forward" is W minus S, or the left
// stick's Y, and whichever is pushed furthest wins, so a player can switch from
// keyboard to pad mid-game without anything being told.
//
// How it connects: reads an Input, which reads nothing and is fed by Window.
// Config will load and save these bindings once assets/ exists.
//
//     ActionMap actions;
//     actions.bind("jump", Key::Space);
//     actions.bind("jump", GamepadButton::A);
//     actions.bind_axis("forward", Key::S, Key::W);      // negative, positive
//     actions.bind_axis("forward", GamepadAxis::LeftY, -1.0f);
//
//     if (actions.pressed(input, "jump")) player.jump();
//     player.move(actions.axis(input, "forward"));

#pragma once

#include "d1/platform/input.h"

#include <string>
#include <string_view>
#include <vector>

namespace d1 {

// One way an action can be triggered. Stored as a kind plus the code, the same
// shape gfx::MaterialValue uses and for the same reason: several unrelated
// types in one list, readable without any machinery.
struct ActionBinding {
    enum class Kind { Key, MouseButton, GamepadButton };

    Kind kind = Kind::Key;
    int  code = 0;  // a Key, MouseButton or GamepadButton, cast to int
};

// One way an axis can be driven. A key pair reads as -1, 0 or +1; a gamepad
// axis reads its value, multiplied by `scale` — which is how SDL's downward Y
// becomes a forward that grows away from the player.
struct AxisBinding {
    enum class Kind { KeyPair, GamepadAxis, GamepadStick };

    Kind  kind      = Kind::KeyPair;
    int   negative  = 0;    // a Key, for KeyPair
    int   positive  = 0;    // a Key, for KeyPair
    int   axis      = 0;    // a GamepadAxis, for the other two
    float scale     = 1.0f;
    float deadzone  = 0.18f;
};

class ActionMap {
public:
    // Several bindings for one name accumulate rather than replace — that is
    // how a key and a pad button end up meaning the same thing.
    void bind(std::string_view action, Key key);
    void bind(std::string_view action, MouseButton button);
    void bind(std::string_view action, GamepadButton button);

    // Two keys making one axis: pressing `positive` reads +1, `negative` -1,
    // both or neither reads 0.
    void bind_axis(std::string_view name, Key negative, Key positive);

    // A gamepad axis. `scale` of -1 flips it; the deadzone is applied to this
    // axis alone, which is right for a trigger and rough for a stick — use
    // bind_stick for a stick, which deadzones the pair together.
    void bind_axis(std::string_view name, GamepadAxis axis, float scale = 1.0f,
                   float deadzone = 0.18f);

    // One component of a stick, with the radial deadzone applied to the pair.
    // `axis` must be one of the four stick axes.
    void bind_stick(std::string_view name, GamepadAxis axis, float scale = 1.0f,
                    float deadzone = 0.18f);

    void clear(std::string_view action);   // forget every binding for one name
    void clear_all();

    // Any binding satisfies it. A name with no bindings is simply never on,
    // rather than an error — a game may ship with an action nobody has bound.
    bool down(const Input& input, std::string_view action) const;
    bool pressed(const Input& input, std::string_view action) const;
    bool released(const Input& input, std::string_view action) const;

    // The binding pushed furthest wins, so keyboard and pad can both be live
    // without one cancelling the other. Range is -1..1 for sticks and key
    // pairs, 0..1 for triggers.
    float axis(const Input& input, std::string_view name, int pad = 0) const;

    // The common pair: two axis names as one vector, ready to drive movement.
    Vec2 axis2(const Input& input, std::string_view x, std::string_view y, int pad = 0) const;

    const std::vector<ActionBinding>* bindings(std::string_view action) const;
    const std::vector<AxisBinding>*   axis_bindings(std::string_view name) const;

private:
    struct Action {
        std::string                name;
        std::vector<ActionBinding> bindings;
    };
    struct Axis {
        std::string              name;
        std::vector<AxisBinding> bindings;
    };

    Action& action_slot(std::string_view name);
    Axis&   axis_slot(std::string_view name);

    std::vector<Action> actions_;
    std::vector<Axis>   axes_;
};

}  // namespace d1
