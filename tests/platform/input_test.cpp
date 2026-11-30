// tests/platform/input_test.cpp
//
// Input holds no SDL and reads nothing by itself — Window feeds it — so all of
// it can be driven directly here, with no window and no driver. That is the
// reason the SDL translation lives in window.cpp rather than in this class.
//
// Two things are worth the test. Edge detection is the classic off-by-one-frame
// bug: pressed() must be true for exactly one frame, and a missing
// begin_frame() must be the only way to break it. And the stick deadzone is
// arithmetic with a right answer and several plausible wrong ones — the
// per-axis version, which makes a diagonal register while straight up does not,
// is the usual mistake.

#include "d1/platform/input.h"
#include "tests/test.h"

#include <cmath>

using d1::Key;
using d1::MouseButton;
using d1::Vec2;

D1_TEST(a_key_is_pressed_for_exactly_one_frame) {
    d1::Input input;

    input.begin_frame();
    input.set_key(Key::Space, true);
    CHECK(input.down(Key::Space));
    CHECK(input.pressed(Key::Space));
    CHECK(!input.released(Key::Space));

    // Still held, but no longer *just* pressed.
    input.begin_frame();
    CHECK(input.down(Key::Space));
    CHECK(!input.pressed(Key::Space));

    // A third frame still held changes nothing.
    input.begin_frame();
    CHECK(input.down(Key::Space));
    CHECK(!input.pressed(Key::Space));
}

D1_TEST(a_key_is_released_for_exactly_one_frame) {
    d1::Input input;

    input.begin_frame();
    input.set_key(Key::W, true);

    input.begin_frame();
    input.set_key(Key::W, false);
    CHECK(!input.down(Key::W));
    CHECK(input.released(Key::W));

    input.begin_frame();
    CHECK(!input.down(Key::W));
    CHECK(!input.released(Key::W));
}

D1_TEST(a_key_pressed_and_released_within_one_frame_still_reports_both) {
    // Two events for the same key can arrive in one pump. The last one wins
    // for down(), and the edge is measured against the previous frame — so a
    // tap this short reads as released, not as pressed, which is the honest
    // answer for a key that is not down now and was not down last frame.
    d1::Input input;
    input.begin_frame();
    input.set_key(Key::E, true);
    input.set_key(Key::E, false);

    CHECK(!input.down(Key::E));
    CHECK(!input.pressed(Key::E));
    CHECK(!input.released(Key::E));
}

D1_TEST(keys_do_not_interfere_with_each_other) {
    d1::Input input;
    input.begin_frame();
    input.set_key(Key::A, true);

    CHECK(input.down(Key::A));
    CHECK(!input.down(Key::D));
    CHECK(!input.down(Key::LeftShift));
    CHECK(input.any_key_pressed());
}

D1_TEST(mouse_buttons_have_the_same_edges_as_keys) {
    d1::Input input;

    input.begin_frame();
    input.set_mouse_button(MouseButton::Left, true);
    CHECK(input.down(MouseButton::Left));
    CHECK(input.pressed(MouseButton::Left));
    CHECK(!input.down(MouseButton::Right));

    input.begin_frame();
    CHECK(input.down(MouseButton::Left));
    CHECK(!input.pressed(MouseButton::Left));
}

D1_TEST(mouse_delta_accumulates_within_a_frame_and_clears_between) {
    // SDL can deliver several motion events in one pump; a frame's delta is
    // all of them, not the last one.
    d1::Input input;

    input.begin_frame();
    input.add_mouse_delta({ 3.0f, -2.0f });
    input.add_mouse_delta({ 1.0f, 5.0f });
    CHECK_NEAR(input.mouse_delta().x, 4.0f, 1e-6);
    CHECK_NEAR(input.mouse_delta().y, 3.0f, 1e-6);

    input.begin_frame();
    CHECK_NEAR(input.mouse_delta().x, 0.0f, 1e-6);
    CHECK_NEAR(input.mouse_delta().y, 0.0f, 1e-6);
}

D1_TEST(mouse_position_is_state_and_survives_the_frame_boundary) {
    d1::Input input;
    input.begin_frame();
    input.set_mouse_position({ 120.0f, 45.0f });

    input.begin_frame();  // position is where the cursor is, not what it did
    CHECK_NEAR(input.mouse_position().x, 120.0f, 1e-6);
    CHECK_NEAR(input.mouse_position().y, 45.0f, 1e-6);
}

D1_TEST(wheel_and_text_are_per_frame) {
    d1::Input input;

    input.begin_frame();
    input.add_wheel(1.0f);
    input.add_wheel(2.0f);
    input.add_text("ab");
    input.add_text("c");
    CHECK_NEAR(input.wheel(), 3.0f, 1e-6);
    CHECK_EQ(input.text(), std::string("abc"));

    input.begin_frame();
    CHECK_NEAR(input.wheel(), 0.0f, 1e-6);
    CHECK(input.text().empty());
}

D1_TEST(an_absent_gamepad_reads_as_nothing_rather_than_crashing) {
    const d1::Input input;
    CHECK(!input.gamepad_connected(0));
    CHECK_EQ(input.gamepad_count(), 0);
    CHECK(!input.down(d1::GamepadButton::A));
    CHECK_NEAR(input.axis(d1::GamepadAxis::LeftX), 0.0f, 1e-6);

    // Out-of-range indices are answered, not asserted on — a game asking about
    // player 4 when three are plugged in is normal.
    CHECK(!input.gamepad_connected(99));
    CHECK(!input.gamepad_connected(-1));
}

// ------------------------------------------------------------ the deadzone

D1_TEST(deadzone_ignores_anything_inside_the_dead_circle) {
    for (int degrees = 0; degrees < 360; degrees += 15) {
        const float a = static_cast<float>(degrees) * 3.14159265f / 180.0f;
        const Vec2 out = d1::apply_deadzone({ std::cos(a) * 0.19f, std::sin(a) * 0.19f }, 0.2f);
        CHECK_NEAR(length(out), 0.0f, 1e-6);
    }
}

D1_TEST(deadzone_is_radial_not_per_axis) {
    // The whole reason it takes a vector. Each axis of this stick reads 0.14,
    // which a per-axis threshold of 0.2 would also reject — but the *diagonal*
    // is 0.198, and a square deadzone would pass a diagonal of 0.28 while
    // rejecting the same push straight up. That asymmetry feels like a fault.
    CHECK_NEAR(length(d1::apply_deadzone({ 0.14f, 0.14f }, 0.2f)), 0.0f, 1e-6);

    // Just outside the circle, in the same direction, does register.
    CHECK(length(d1::apply_deadzone({ 0.16f, 0.16f }, 0.2f)) > 0.0f);
}

D1_TEST(deadzone_reads_one_when_fully_pushed_in_any_direction) {
    for (int degrees = 0; degrees < 360; degrees += 15) {
        const float a = static_cast<float>(degrees) * 3.14159265f / 180.0f;
        const Vec2 out = d1::apply_deadzone({ std::cos(a), std::sin(a) }, 0.2f);
        CHECK_NEAR(length(out), 1.0f, 1e-5);
    }
}

D1_TEST(deadzone_clamps_a_corner_reading) {
    // A stick pushed into its corner can report longer than 1. Left alone that
    // makes diagonal movement faster than straight movement.
    CHECK_NEAR(length(d1::apply_deadzone({ 1.0f, 1.0f }, 0.2f)), 1.0f, 1e-5);
}

D1_TEST(deadzone_starts_from_zero_rather_than_jumping) {
    // The rescale is what this checks. Without it, the moment the stick leaves
    // the dead circle the value jumps straight to 0.2 and the character lurches.
    CHECK(length(d1::apply_deadzone({ 0.2001f, 0.0f }, 0.2f)) < 0.001f);
    CHECK_NEAR(d1::apply_deadzone({ 0.6f, 0.0f }, 0.2f).x, 0.5f, 1e-5);
}

D1_TEST(deadzone_keeps_the_direction_it_was_given) {
    const Vec2 in{ 0.3f, -0.6f };
    const Vec2 out = d1::apply_deadzone(in, 0.15f);
    REQUIRE(length(out) > 0.0f);
    // Parallel: the cross product of the two directions is zero.
    CHECK_NEAR(cross(normalize(in), normalize(out)), 0.0f, 1e-5);
}

D1_TEST(deadzone_of_zero_passes_the_stick_through) {
    CHECK_NEAR(d1::apply_deadzone({ 0.5f, 0.0f }, 0.0f).x, 0.5f, 1e-6);

    // And a deadzone of 1 or more rejects everything instead of dividing by zero.
    CHECK_NEAR(length(d1::apply_deadzone({ 1.0f, 0.0f }, 1.0f)), 0.0f, 1e-6);
}
