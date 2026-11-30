// tests/platform/action_map_test.cpp
//
// The whole point of an ActionMap is that two devices can mean the same thing
// at once, and that the game never has to ask which one the player used. Those
// are the behaviours worth pinning down: bindings accumulate rather than
// replace, an unbound name is silent rather than an error, and an axis takes
// whichever binding is pushed furthest instead of adding them up.
//
// Input is driven directly here, so none of this needs a window.

#include "d1/platform/action_map.h"
#include "tests/test.h"

using d1::Key;
using d1::MouseButton;

D1_TEST(bindings_for_one_action_accumulate) {
    // Two of the *same* kind, not one of each: an earlier version of this test
    // bound a key, a pad button and a mouse button, which still counted three
    // even when the key overload was replacing rather than adding. Each
    // overload has to be checked against itself.
    d1::ActionMap keys;
    keys.bind("jump", Key::Space);
    keys.bind("jump", Key::W);
    const auto* key_list = keys.bindings("jump");
    REQUIRE(key_list != nullptr);
    CHECK_EQ(key_list->size(), size_t(2));

    d1::ActionMap pad;
    pad.bind("jump", d1::GamepadButton::A);
    pad.bind("jump", d1::GamepadButton::B);
    const auto* pad_list = pad.bindings("jump");
    REQUIRE(pad_list != nullptr);
    CHECK_EQ(pad_list->size(), size_t(2));

    d1::ActionMap mouse;
    mouse.bind("fire", MouseButton::Left);
    mouse.bind("fire", MouseButton::Right);
    const auto* mouse_list = mouse.bindings("fire");
    REQUIRE(mouse_list != nullptr);
    CHECK_EQ(mouse_list->size(), size_t(2));

    // And the mixed case still works.
    d1::ActionMap mixed;
    mixed.bind("jump", Key::Space);
    mixed.bind("jump", d1::GamepadButton::A);
    mixed.bind("jump", MouseButton::Middle);
    const auto* mixed_list = mixed.bindings("jump");
    REQUIRE(mixed_list != nullptr);
    CHECK_EQ(mixed_list->size(), size_t(3));
}

D1_TEST(any_binding_satisfies_the_action) {
    d1::ActionMap actions;
    actions.bind("jump", Key::Space);
    actions.bind("jump", Key::W);

    d1::Input input;
    input.begin_frame();
    CHECK(!actions.down(input, "jump"));

    // Either key on its own fires it, which is the point of a binding list.
    input.set_key(Key::Space, true);
    CHECK(actions.down(input, "jump"));
    input.set_key(Key::Space, false);
    CHECK(!actions.down(input, "jump"));

    input.set_key(Key::W, true);
    CHECK(actions.down(input, "jump"));
    CHECK(actions.pressed(input, "jump"));

    input.begin_frame();
    CHECK(actions.down(input, "jump"));
    CHECK(!actions.pressed(input, "jump"));  // held, not newly pressed

    input.begin_frame();
    input.set_key(Key::W, false);
    CHECK(actions.released(input, "jump"));
}

D1_TEST(an_unbound_action_is_silent_rather_than_an_error) {
    // A game may ship with an action nobody has bound yet. It should simply
    // never fire, not assert and not log every frame.
    const d1::ActionMap actions;
    d1::Input input;
    input.begin_frame();

    CHECK(!actions.down(input, "nothing_is_bound_to_this"));
    CHECK(!actions.pressed(input, "nothing_is_bound_to_this"));
    CHECK(!actions.released(input, "nothing_is_bound_to_this"));
    CHECK_NEAR(actions.axis(input, "also_unbound"), 0.0f, 1e-6);
    CHECK(actions.bindings("nothing") == nullptr);
}

D1_TEST(a_key_pair_reads_minus_one_zero_and_one) {
    d1::ActionMap actions;
    actions.bind_axis("forward", Key::S, Key::W);  // negative, positive

    d1::Input input;
    input.begin_frame();
    CHECK_NEAR(actions.axis(input, "forward"), 0.0f, 1e-6);

    input.set_key(Key::W, true);
    CHECK_NEAR(actions.axis(input, "forward"), 1.0f, 1e-6);

    input.set_key(Key::S, true);
    // Both held cancels out, which is what pressing forward and back means.
    CHECK_NEAR(actions.axis(input, "forward"), 0.0f, 1e-6);

    input.set_key(Key::W, false);
    CHECK_NEAR(actions.axis(input, "forward"), -1.0f, 1e-6);
}

D1_TEST(clearing_forgets_one_action_and_leaves_the_others) {
    d1::ActionMap actions;
    actions.bind("jump", Key::Space);
    actions.bind("fire", Key::LeftCtrl);

    actions.clear("jump");

    const auto* jump = actions.bindings("jump");
    REQUIRE(jump != nullptr);
    CHECK(jump->empty());

    const auto* fire = actions.bindings("fire");
    REQUIRE(fire != nullptr);
    CHECK_EQ(fire->size(), size_t(1));

    actions.clear_all();
    CHECK(actions.bindings("fire") == nullptr);
}

D1_TEST(an_axis_takes_the_binding_pushed_furthest) {
    // Keyboard and pad are both live at once. Summing them would let a resting
    // stick's drift cancel a key that is fully held, and would let the two add
    // up past 1; taking the largest lets a player switch device mid-game
    // without anything being told.
    d1::ActionMap actions;
    actions.bind_axis("forward", Key::S, Key::W);
    actions.bind_axis("forward", d1::GamepadAxis::LeftY, -1.0f);

    d1::Input input;
    input.begin_frame();
    input.set_key(Key::W, true);

    // No pad connected, so its binding contributes nothing and the key wins.
    CHECK_NEAR(actions.axis(input, "forward"), 1.0f, 1e-6);
}

D1_TEST(axis2_pairs_two_axes_into_a_vector) {
    d1::ActionMap actions;
    actions.bind_axis("right", Key::A, Key::D);
    actions.bind_axis("forward", Key::S, Key::W);

    d1::Input input;
    input.begin_frame();
    input.set_key(Key::D, true);
    input.set_key(Key::S, true);

    const d1::Vec2 move = actions.axis2(input, "right", "forward");
    CHECK_NEAR(move.x, 1.0f, 1e-6);
    CHECK_NEAR(move.y, -1.0f, 1e-6);
}
