#include "d1/platform/action_map.h"

#include "d1/math/scalar.h"

#include <cmath>

namespace d1 {
namespace {

// Whether a single binding is currently satisfied, using whichever of the
// three question forms the caller asked for.
enum class Edge { Down, Pressed, Released };

bool test(const Input& input, const ActionBinding& binding, Edge edge, int pad) {
    switch (binding.kind) {
        case ActionBinding::Kind::Key: {
            const Key key = static_cast<Key>(binding.code);
            if (edge == Edge::Down) return input.down(key);
            if (edge == Edge::Pressed) return input.pressed(key);
            return input.released(key);
        }
        case ActionBinding::Kind::MouseButton: {
            const MouseButton button = static_cast<MouseButton>(binding.code);
            if (edge == Edge::Down) return input.down(button);
            if (edge == Edge::Pressed) return input.pressed(button);
            return input.released(button);
        }
        case ActionBinding::Kind::GamepadButton: {
            const GamepadButton button = static_cast<GamepadButton>(binding.code);
            if (edge == Edge::Down) return input.down(button, pad);
            if (edge == Edge::Pressed) return input.pressed(button, pad);
            return input.released(button, pad);
        }
    }
    return false;
}

// The value one axis binding is producing right now.
float value_of(const Input& input, const AxisBinding& binding, int pad) {
    switch (binding.kind) {
        case AxisBinding::Kind::KeyPair: {
            const float positive = input.down(static_cast<Key>(binding.positive)) ? 1.0f : 0.0f;
            const float negative = input.down(static_cast<Key>(binding.negative)) ? 1.0f : 0.0f;
            // Both held cancels out, which is what a player pressing left and
            // right at once means.
            return (positive - negative) * binding.scale;
        }
        case AxisBinding::Kind::GamepadAxis: {
            const float raw = input.axis(static_cast<GamepadAxis>(binding.axis), pad);
            if (std::fabs(raw) <= binding.deadzone) return 0.0f;

            // Rescaled past the deadzone, the same way apply_deadzone does it
            // for a pair, so crossing the edge starts from nothing.
            const float sign_of    = raw < 0.0f ? -1.0f : 1.0f;
            const float magnitude  = (std::fabs(raw) - binding.deadzone) / (1.0f - binding.deadzone);
            return sign_of * min(magnitude, 1.0f) * binding.scale;
        }
        case AxisBinding::Kind::GamepadStick: {
            // The whole stick is deadzoned together, then this component read
            // off it — which is why a stick pushed diagonally behaves the same
            // as one pushed straight.
            const GamepadAxis axis = static_cast<GamepadAxis>(binding.axis);
            const bool        left = axis == GamepadAxis::LeftX || axis == GamepadAxis::LeftY;
            const Vec2 stick = left ? input.left_stick(pad, binding.deadzone)
                                    : input.right_stick(pad, binding.deadzone);

            // left_stick/right_stick have already flipped Y to grow upward.
            const bool is_x = axis == GamepadAxis::LeftX || axis == GamepadAxis::RightX;
            return (is_x ? stick.x : stick.y) * binding.scale;
        }
    }
    return 0.0f;
}

}  // namespace

ActionMap::Action& ActionMap::action_slot(std::string_view name) {
    for (Action& action : actions_) {
        if (action.name == name) return action;
    }
    actions_.push_back({ std::string(name), {} });
    return actions_.back();
}

ActionMap::Axis& ActionMap::axis_slot(std::string_view name) {
    for (Axis& axis : axes_) {
        if (axis.name == name) return axis;
    }
    axes_.push_back({ std::string(name), {} });
    return axes_.back();
}

void ActionMap::bind(std::string_view action, Key key) {
    action_slot(action).bindings.push_back(
        { ActionBinding::Kind::Key, static_cast<int>(key) });
}

void ActionMap::bind(std::string_view action, MouseButton button) {
    action_slot(action).bindings.push_back(
        { ActionBinding::Kind::MouseButton, static_cast<int>(button) });
}

void ActionMap::bind(std::string_view action, GamepadButton button) {
    action_slot(action).bindings.push_back(
        { ActionBinding::Kind::GamepadButton, static_cast<int>(button) });
}

void ActionMap::bind_axis(std::string_view name, Key negative, Key positive) {
    AxisBinding binding;
    binding.kind     = AxisBinding::Kind::KeyPair;
    binding.negative = static_cast<int>(negative);
    binding.positive = static_cast<int>(positive);
    axis_slot(name).bindings.push_back(binding);
}

void ActionMap::bind_axis(std::string_view name, GamepadAxis axis, float scale, float deadzone) {
    AxisBinding binding;
    binding.kind     = AxisBinding::Kind::GamepadAxis;
    binding.axis     = static_cast<int>(axis);
    binding.scale    = scale;
    binding.deadzone = deadzone;
    axis_slot(name).bindings.push_back(binding);
}

void ActionMap::bind_stick(std::string_view name, GamepadAxis axis, float scale, float deadzone) {
    AxisBinding binding;
    binding.kind     = AxisBinding::Kind::GamepadStick;
    binding.axis     = static_cast<int>(axis);
    binding.scale    = scale;
    binding.deadzone = deadzone;
    axis_slot(name).bindings.push_back(binding);
}

void ActionMap::clear(std::string_view action) {
    for (Action& a : actions_) {
        if (a.name == action) a.bindings.clear();
    }
    for (Axis& a : axes_) {
        if (a.name == action) a.bindings.clear();
    }
}

void ActionMap::clear_all() {
    actions_.clear();
    axes_.clear();
}

const std::vector<ActionBinding>* ActionMap::bindings(std::string_view action) const {
    for (const Action& a : actions_) {
        if (a.name == action) return &a.bindings;
    }
    return nullptr;
}

const std::vector<AxisBinding>* ActionMap::axis_bindings(std::string_view name) const {
    for (const Axis& a : axes_) {
        if (a.name == name) return &a.bindings;
    }
    return nullptr;
}

bool ActionMap::down(const Input& input, std::string_view action) const {
    const std::vector<ActionBinding>* list = bindings(action);
    if (list == nullptr) return false;
    for (const ActionBinding& binding : *list) {
        if (test(input, binding, Edge::Down, 0)) return true;
    }
    return false;
}

bool ActionMap::pressed(const Input& input, std::string_view action) const {
    const std::vector<ActionBinding>* list = bindings(action);
    if (list == nullptr) return false;
    for (const ActionBinding& binding : *list) {
        if (test(input, binding, Edge::Pressed, 0)) return true;
    }
    return false;
}

bool ActionMap::released(const Input& input, std::string_view action) const {
    const std::vector<ActionBinding>* list = bindings(action);
    if (list == nullptr) return false;
    for (const ActionBinding& binding : *list) {
        if (test(input, binding, Edge::Released, 0)) return true;
    }
    return false;
}

float ActionMap::axis(const Input& input, std::string_view name, int pad) const {
    const std::vector<AxisBinding>* list = axis_bindings(name);
    if (list == nullptr) return 0.0f;

    // The binding pushed furthest wins, rather than the sum. Summing would let
    // a resting stick's leftover drift cancel a key that is fully held, and
    // would let two devices add up past 1.
    float best = 0.0f;
    for (const AxisBinding& binding : *list) {
        const float value = value_of(input, binding, pad);
        if (std::fabs(value) > std::fabs(best)) best = value;
    }
    return best;
}

Vec2 ActionMap::axis2(const Input& input, std::string_view x, std::string_view y, int pad) const {
    return { axis(input, x, pad), axis(input, y, pad) };
}

}  // namespace d1
