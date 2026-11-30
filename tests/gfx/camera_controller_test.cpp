// tests/gfx/camera_controller_test.cpp
//
// Controllers are handed plain numbers rather than reading a keyboard, so all
// of this runs with no window and no driver. That is the point of the design
// and it is what makes the feel details testable at all: that strafing never
// drifts you upward, that diagonal movement is not faster than straight, that
// a mouse aims the same at 30 fps as at 200, and that an orbit camera is
// exactly where it claims to be.
//
// Each was proven in a scratchpad first, by trigonometry or by running the same
// motion at two frame rates, before any of it was written here.

#include "d1/gfx/camera_controller.h"
#include "d1/math/scalar.h"
#include "tests/test.h"

#include <cmath>

using d1::gfx::Camera;
using d1::gfx::CameraInput;
using d1::gfx::FirstPersonController;
using d1::gfx::FlyController;
using d1::gfx::LookAngles;
using d1::gfx::OrbitController;

// ----------------------------------------------------------------- look angles

D1_TEST(strafing_never_drifts_you_vertically) {
    // The bug this guards: build `right` from the full orientation the wrong
    // way and it tilts with pitch, so sidestepping while looking up slowly
    // lifts you off the ground. Nothing about it looks wrong in the code.
    LookAngles look;
    for (float pitch : { -89.0f, -45.0f, 0.0f, 30.0f, 89.0f }) {
        for (float yaw : { 0.0f, 37.0f, 150.0f, -120.0f }) {
            look.yaw   = d1::radians(yaw);
            look.pitch = d1::radians(pitch);

            CHECK_NEAR(look.right().y, 0.0, 1e-5);
            CHECK_NEAR(look.ground_forward().y, 0.0, 1e-6);
            CHECK_NEAR(d1::length(look.ground_forward()), 1.0, 1e-5);
        }
    }
}

D1_TEST(ground_directions_agree_with_the_full_ones_when_level) {
    // ground_forward comes from yaw alone rather than from flattening forward(),
    // because flattening is a zero vector when looking straight up. The two must
    // still be the same thing when there is no pitch, or one of them is wrong.
    LookAngles look;
    for (float yaw : { 0.0f, 45.0f, 90.0f, 179.0f, -63.0f }) {
        look.yaw   = d1::radians(yaw);
        look.pitch = 0.0f;
        CHECK_NEARLY_EQ(look.ground_forward(), look.forward(), 1e-5f);
    }
}

D1_TEST(pitch_cannot_tilt_the_strafing_direction) {
    // Why there is no "ground_right": pitch turns *about* the right axis, so
    // right() is the same vector at every pitch. Worth pinning down, because it
    // is the reason sidestepping while looking up cannot lift you off the
    // ground — and if the rotation order in orientation() were ever swapped,
    // this is what would notice.
    LookAngles level, steep;
    level.yaw = steep.yaw = d1::radians(52.0f);
    steep.pitch           = d1::radians(80.0f);

    CHECK_NEARLY_EQ(level.right(), steep.right(), 1e-6f);
    CHECK_NEAR(steep.right().y, 0.0, 1e-6);
}

D1_TEST(pitch_stops_short_of_straight_up_and_down) {
    LookAngles look;
    CameraInput input;
    input.look_pixels = { 0.0f, -100000.0f };   // shove the mouse up forever
    look.turn(input, 1.0f / 60.0f);
    CHECK_NEAR(look.pitch, look.pitch_max, 1e-6);
    CHECK_LT(look.pitch, d1::radians(90.0f));

    input.look_pixels = { 0.0f, 100000.0f };
    look.turn(input, 1.0f / 60.0f);
    CHECK_NEAR(look.pitch, look.pitch_min, 1e-6);
    CHECK_GT(look.pitch, d1::radians(-90.0f));

    // Yaw has no limit — turning round and round is the point.
    look.yaw = 0.0f;
    input.look_pixels = { 5000.0f, 0.0f };
    look.turn(input, 1.0f / 60.0f);
    CHECK_LT(look.yaw, -1.0f);
}

D1_TEST(the_mouse_aims_the_same_at_any_frame_rate) {
    // A mouse delta is a distance already travelled, so scaling it by dt would
    // make aiming depend on the frame rate — the same pixel sweep would turn
    // you further on a slow machine. A stick is a rate, so it must be scaled.
    LookAngles slow, fast;
    CameraInput input;
    input.look_pixels = { 400.0f, 0.0f };

    slow.turn(input, 1.0f / 30.0f);
    fast.turn(input, 1.0f / 240.0f);
    CHECK_NEAR(slow.yaw, fast.yaw, 1e-9);        // identical, dt ignored

    LookAngles stick_slow, stick_fast;
    CameraInput held;
    held.look_rate = { 1.0f, 0.0f };
    // One second of holding the stick, at two frame rates.
    for (int i = 0; i < 30; ++i) stick_slow.turn(held, 1.0f / 30.0f);
    for (int i = 0; i < 240; ++i) stick_fast.turn(held, 1.0f / 240.0f);
    CHECK_NEAR(stick_slow.yaw, stick_fast.yaw, 1e-4);
    CHECK_NEAR(stick_slow.yaw, -stick_slow.stick_speed, 1e-4);
}

D1_TEST(a_negative_sensitivity_inverts_that_axis) {
    LookAngles normal, inverted;
    inverted.mouse_sensitivity = -normal.mouse_sensitivity;

    CameraInput input;
    input.look_pixels = { 0.0f, -50.0f };
    normal.turn(input, 0.016f);
    inverted.turn(input, 0.016f);

    CHECK_GT(normal.pitch, 0.0f);     // mouse up looks up
    CHECK_LT(inverted.pitch, 0.0f);   // ...and down, for a player who wants that
    CHECK_NEAR(normal.pitch, -inverted.pitch, 1e-7);
}

// ------------------------------------------------------------------- fly

D1_TEST(flying_diagonally_is_not_faster_than_flying_straight) {
    // The oldest bug in first-person movement: holding forward and strafe at
    // once travels 1.41 times as fast, so the way to run is to walk sideways.
    Camera camera;
    FlyController straight, diagonal;
    straight.speed = diagonal.speed = 10.0f;

    CameraInput forward_only;
    forward_only.move = { 0.0f, 1.0f };
    CameraInput both;
    both.move = { 1.0f, 1.0f };

    straight.update(camera, forward_only, 1.0f);
    diagonal.update(camera, both, 1.0f);

    CHECK_NEAR(d1::length(straight.position), 10.0, 1e-4);
    CHECK_NEAR(d1::length(diagonal.position), 10.0, 1e-4);
}

D1_TEST(a_half_pushed_stick_moves_at_half_speed) {
    // The other half of that: shortening a long vector must not *lengthen* a
    // short one, or a gamepad loses every speed except full pelt.
    Camera camera;
    FlyController fly;
    fly.speed = 10.0f;

    CameraInput gentle;
    gentle.move = { 0.0f, 0.5f };
    fly.update(camera, gentle, 1.0f);
    CHECK_NEAR(d1::length(fly.position), 5.0, 1e-4);
}

D1_TEST(flying_goes_where_you_are_looking_including_upward) {
    Camera camera;
    FlyController fly;
    fly.speed      = 12.0f;
    fly.look.pitch = d1::radians(40.0f);

    CameraInput input;
    input.move = { 0.0f, 1.0f };
    fly.update(camera, input, 0.25f);

    CHECK_NEAR(d1::length(fly.position), 12.0 * 0.25, 1e-4);
    // Independent route: the climb is speed * dt * sin(pitch), by trigonometry.
    CHECK_NEAR(fly.position.y, 12.0 * 0.25 * std::sin(d1::radians(40.0f)), 1e-4);
    CHECK(camera.position() == fly.position);
}

D1_TEST(flying_covers_the_same_ground_at_any_frame_rate) {
    const auto run = [](int steps) {
        Camera camera;
        FlyController fly;
        fly.speed = 9.0f;
        CameraInput input;
        input.move = { 0.0f, 1.0f };
        for (int i = 0; i < steps; ++i) {
            fly.update(camera, input, 1.0f / static_cast<float>(steps));
        }
        return d1::length(fly.position);
    };
    CHECK_NEAR(run(30), 9.0, 1e-3);
    CHECK_NEAR(run(144), 9.0, 1e-3);
    CHECK_NEAR(run(1000), 9.0, 1e-3);
}

D1_TEST(sprinting_multiplies_the_speed_and_nothing_else) {
    Camera camera;
    FlyController walk, run;
    walk.speed = run.speed = 5.0f;
    run.sprint_multiplier  = 3.0f;

    CameraInput normal;
    normal.move = { 0.0f, 1.0f };
    CameraInput fast = normal;
    fast.sprint      = true;

    walk.update(camera, normal, 1.0f);
    run.update(camera, fast, 1.0f);

    CHECK_NEAR(d1::length(run.position), d1::length(walk.position) * 3.0, 1e-4);
}

// ----------------------------------------------------------- first person

D1_TEST(walking_stays_on_the_ground_however_you_look) {
    // The line that makes this a walk rather than a flight. Look at the sky,
    // hold forward, and you must walk forward rather than take off.
    for (float pitch : { -85.0f, -30.0f, 0.0f, 45.0f, 85.0f }) {
        Camera camera;
        FirstPersonController walker;
        walker.speed      = 6.0f;
        walker.look.pitch = d1::radians(pitch);
        walker.look.yaw   = d1::radians(33.0f);

        CameraInput input;
        input.move = { 0.4f, 1.0f };
        input.lift = 1.0f;        // and ignored: feet do not fly
        walker.update(camera, input, 0.5f);

        CHECK_NEAR(walker.position.y, 0.0, 1e-6);
        // It still went somewhere — a test that passes because nothing moved
        // would be worthless.
        CHECK_GT(d1::length(walker.position), 1.0f);
    }
}

D1_TEST(walking_follows_the_direction_you_face) {
    Camera camera;
    FirstPersonController walker;
    walker.speed    = 10.0f;
    walker.look.yaw = d1::radians(90.0f);

    CameraInput input;
    input.move = { 0.0f, 1.0f };
    walker.update(camera, input, 1.0f);

    // Yaw of +90 about up turns the engine's forward (-Z) to face -X.
    const d1::Vec3 due_west{ -1.0f, 0.0f, 0.0f };
    CHECK_NEARLY_EQ(d1::normalize(walker.position), due_west, 1e-5f);
    CHECK_NEAR(d1::length(walker.position), 10.0, 1e-4);
}

D1_TEST(the_camera_sits_at_eye_height_above_the_feet) {
    // position is the feet, so that standing on a floor is a matter of setting
    // y rather than remembering to subtract a head.
    Camera camera;
    FirstPersonController walker;
    walker.position   = { 4.0f, 12.0f, -3.0f };   // on a balcony
    walker.eye_height = 1.7f;

    walker.update(camera, CameraInput{}, 0.016f);

    const d1::Vec3 expected_eyes{ 4.0f, 13.7f, -3.0f };
    CHECK_NEARLY_EQ(camera.position(), expected_eyes, 1e-5f);
    CHECK_NEAR(walker.position.y, 12.0, 1e-6);   // the feet did not move
}

// ------------------------------------------------------------------ orbit

D1_TEST(orbit_stays_exactly_its_distance_from_the_target) {
    Camera camera;
    OrbitController orbit;
    orbit.target = { -4.0f, 3.0f, 7.0f };

    for (float distance : { 1.0f, 12.5f, 400.0f }) {
        for (float yaw : { 0.0f, 90.0f, 217.0f, -140.0f }) {
            for (float pitch : { -80.0f, -25.0f, 0.0f, 60.0f }) {
                orbit.distance   = distance;
                orbit.look.yaw   = d1::radians(yaw);
                orbit.look.pitch = d1::radians(pitch);
                orbit.update(camera, CameraInput{}, 0.0f);

                CHECK_NEAR(d1::length(camera.position() - orbit.target), distance, 1e-2);
                // And a second, independent claim: it is actually looking at it.
                CHECK_NEARLY_EQ(d1::normalize(orbit.target - camera.position()),
                                camera.forward(), 1e-4f);
            }
        }
    }
}

D1_TEST(the_orbit_target_lands_in_the_middle_of_the_screen) {
    // The same claim as above, arrived at through the matrices instead of the
    // vectors — if the projection disagreed with the position, this is what
    // would catch it.
    Camera camera;
    camera.set_viewport(1280, 720);
    camera.set_perspective(d1::radians(60.0f), 0.1f);

    OrbitController orbit;
    orbit.target     = { 5.0f, 2.0f, -9.0f };
    orbit.distance   = 25.0f;
    orbit.look.yaw   = d1::radians(140.0f);
    orbit.look.pitch = d1::radians(-35.0f);
    orbit.update(camera, CameraInput{}, 0.0f);

    d1::Vec3 screen;
    REQUIRE(camera.world_to_screen(orbit.target, screen));
    CHECK_NEAR(screen.x, 640.0, 0.5);
    CHECK_NEAR(screen.y, 360.0, 0.5);
}

D1_TEST(orbiting_downward_sits_below_the_target) {
    Camera camera;
    OrbitController orbit;
    orbit.distance   = 20.0f;
    orbit.look.pitch = d1::radians(35.0f);   // looking up, so the camera is below
    orbit.update(camera, CameraInput{}, 0.0f);

    // Independent route: trigonometry says d * sin(pitch).
    CHECK_NEAR(orbit.target.y - camera.position().y, 20.0 * std::sin(d1::radians(35.0f)), 1e-3);
}

D1_TEST(zoom_clamps_and_never_reaches_the_target) {
    Camera camera;
    OrbitController orbit;
    orbit.distance     = 10.0f;
    orbit.min_distance = 2.0f;
    orbit.max_distance = 50.0f;
    orbit.zoom_speed   = 100.0f;

    CameraInput pull_in;
    pull_in.zoom_rate = -1.0f;
    for (int i = 0; i < 100; ++i) orbit.update(camera, pull_in, 0.1f);
    CHECK_NEAR(orbit.distance, 2.0, 1e-5);
    // Reaching zero would put the camera inside the target and the view would
    // turn inside out, which is why there is a minimum at all.
    CHECK_GT(d1::length(camera.position() - orbit.target), 1.0f);

    CameraInput push_out;
    push_out.zoom_rate = 1.0f;
    for (int i = 0; i < 100; ++i) orbit.update(camera, push_out, 0.1f);
    CHECK_NEAR(orbit.distance, 50.0, 1e-5);
}

D1_TEST(a_wheel_notch_is_worth_the_same_proportion_at_any_distance) {
    // Zoom multiplies rather than adds. A fixed number of metres per notch
    // cannot serve a range from 1 m to 500 m: useful when far away is a jump
    // when close. The ratio is the thing that stays constant.
    Camera camera;
    CameraInput one_notch;
    one_notch.zoom_steps = -1.0f;   // one click closer

    float ratios[3] = {};
    int   i         = 0;
    for (float start : { 2.0f, 30.0f, 400.0f }) {
        OrbitController orbit;
        orbit.distance = start;
        orbit.update(camera, one_notch, 1.0f / 144.0f);
        ratios[i++] = orbit.distance / start;
    }
    CHECK_NEAR(ratios[0], ratios[1], 1e-5);
    CHECK_NEAR(ratios[1], ratios[2], 1e-5);
    CHECK_LT(ratios[0], 1.0f);   // it did move closer

    // And the bug this replaced: a notch must be worth a useful distance, not
    // eight centimetres, whatever the frame rate.
    OrbitController far_away;
    far_away.distance = 34.0f;
    far_away.update(camera, one_notch, 1.0f / 144.0f);
    CHECK_GT(34.0f - far_away.distance, 1.0f);
}

D1_TEST(a_wheel_notch_is_not_affected_by_the_frame_rate) {
    // The bug in one line: wheel notches already happened, so scaling them by
    // dt makes a click worth less on a fast machine. Holding a key is the
    // opposite and must be scaled.
    Camera camera;
    CameraInput notch;
    notch.zoom_steps = -1.0f;

    OrbitController slow, fast;
    slow.distance = fast.distance = 50.0f;
    slow.update(camera, notch, 1.0f / 30.0f);
    fast.update(camera, notch, 1.0f / 240.0f);
    CHECK_NEAR(slow.distance, fast.distance, 1e-5);

    // Holding the key for one second must agree at both frame rates — and must
    // land on the *right* distance, not merely the same one. Comparing the two
    // runs to each other is not enough: with dt dropped, both slam into
    // min_distance and agree there, which is how the first version of this test
    // passed against a deliberately broken controller.
    CameraInput held;
    held.zoom_rate = -1.0f;

    OrbitController held_slow, held_fast;
    held_slow.distance     = held_fast.distance     = 50.0f;
    held_slow.zoom_speed   = held_fast.zoom_speed   = 0.5f;
    held_slow.min_distance = held_fast.min_distance = 0.01f;   // out of the way

    for (int i = 0; i < 30; ++i) held_slow.update(camera, held, 1.0f / 30.0f);
    for (int i = 0; i < 240; ++i) held_fast.update(camera, held, 1.0f / 240.0f);

    // One second at half an e-fold per second, by the algebra rather than by
    // running the code a third time.
    const double expected = 50.0 * std::exp(-0.5);
    CHECK_NEAR(held_slow.distance, expected, 1e-2);
    CHECK_NEAR(held_fast.distance, expected, 1e-2);
}

D1_TEST(zooming_in_then_out_returns_to_where_it_started) {
    Camera camera;
    OrbitController orbit;
    orbit.distance = 37.0f;

    CameraInput in, out;
    in.zoom_steps  = -3.0f;
    out.zoom_steps = 3.0f;
    orbit.update(camera, in, 0.016f);
    CHECK_LT(orbit.distance, 37.0f);
    orbit.update(camera, out, 0.016f);
    CHECK_NEAR(orbit.distance, 37.0, 1e-3);
}

D1_TEST(orbit_ignores_move_and_lift) {
    // An orbit camera is moved by moving its target, not by walking it. Feeding
    // it movement must do nothing, or a shared set of bindings would drag the
    // camera off its own orbit.
    Camera camera;
    OrbitController orbit;
    orbit.distance = 10.0f;
    orbit.update(camera, CameraInput{}, 0.0f);
    const d1::Vec3 before = camera.position();

    CameraInput input;
    input.move = { 1.0f, 1.0f };
    input.lift = 1.0f;
    orbit.update(camera, input, 1.0f);   // no zoom in it, so nothing should move

    CHECK_NEARLY_EQ(camera.position(), before, 1e-5f);
}

// ------------------------------------------------------------------ follow

D1_TEST(follow_keeps_its_distance_and_centres_the_target) {
    Camera camera;
    camera.set_viewport(1280, 720);
    camera.set_perspective(d1::radians(60.0f), 0.1f);

    d1::gfx::FollowController follow;
    follow.target        = { 12.0f, 0.0f, -30.0f };
    follow.target_offset = { 0.0f, 1.6f, 0.0f };
    follow.distance      = 6.0f;
    follow.look.yaw      = d1::radians(40.0f);
    follow.look.pitch    = d1::radians(-15.0f);
    follow.snap();
    follow.update(camera, CameraInput{}, 0.016f);

    const d1::Vec3 head = follow.target + follow.target_offset;
    CHECK_NEAR(d1::length(camera.position() - head), 6.0, 1e-3);

    // It aims at the head rather than the feet, and that lands dead centre.
    d1::Vec3 screen;
    REQUIRE(camera.world_to_screen(head, screen));
    CHECK_NEAR(screen.x, 640.0, 0.5);
    CHECK_NEAR(screen.y, 360.0, 0.5);
}

D1_TEST(follow_lags_behind_a_moving_target_by_a_settled_amount) {
    // A camera welded to a character transmits every twitch. Easing absorbs
    // them — but the lag has to *settle* rather than grow, or the camera falls
    // further behind for as long as the character keeps running.
    Camera camera;
    d1::gfx::FollowController follow;
    follow.half_life     = 0.15f;
    follow.target_offset = d1::axis::zero;
    follow.snap();

    const float speed = 8.0f;
    const float dt    = 1.0f / 120.0f;
    for (int i = 0; i < 1200; ++i) {   // ten seconds of running
        follow.target.x += speed * dt;
        follow.update(camera, CameraInput{}, dt);
    }
    const float lag = follow.target.x - follow.aim.x;

    // The algebra says the lag tends to speed * half_life / ln(2).
    const double limit = static_cast<double>(speed) * 0.15 / std::log(2.0);
    CHECK_NEAR(lag, limit, limit * 0.05);
    CHECK_LT(lag, 3.0f);   // settled, not still growing
}

D1_TEST(follow_lag_barely_moves_with_the_frame_rate) {
    // damp() is exact for a target standing still and very nearly exact for one
    // that keeps moving — the remaining error is the target's own motion being
    // chopped into frames. Under 10% across every frame rate worth having, when
    // the naive per-frame lerp is eight times apart over the same range.
    const auto settled = [](int fps) {
        Camera camera;
        d1::gfx::FollowController follow;
        follow.half_life     = 0.15f;
        follow.target_offset = d1::axis::zero;
        follow.snap();
        const float dt = 1.0f / static_cast<float>(fps);
        for (int i = 0; i < fps * 6; ++i) {
            follow.target.x += 8.0f * dt;
            follow.update(camera, CameraInput{}, dt);
        }
        return follow.target.x - follow.aim.x;
    };
    const float slow = settled(30);
    const float fast = settled(240);
    CHECK_LT(std::fabs(slow - fast) / fast, 0.10f);
}

D1_TEST(snap_puts_the_camera_there_immediately) {
    // Without this, a teleport makes the camera sweep across the whole world.
    Camera camera;
    d1::gfx::FollowController follow;
    follow.target        = { 500.0f, 0.0f, -400.0f };
    follow.target_offset = d1::axis::zero;
    follow.snap();

    CHECK_NEARLY_EQ(follow.aim, follow.target, 1e-5f);
    follow.update(camera, CameraInput{}, 0.016f);
    CHECK_NEAR(d1::length(camera.position() - follow.target), follow.distance, 1e-3);
}

// --------------------------------------------------------------- follow 2D

D1_TEST(inside_the_deadzone_the_camera_does_not_move_at_all) {
    // The whole point of a deadzone: small movements happen against a still
    // background. Track the player exactly and every jump throws the world
    // up and down.
    Camera camera;
    d1::gfx::Follow2DController follow;
    follow.position = { 10.0f, 5.0f };
    follow.deadzone = { 3.0f, 2.0f };

    for (d1::Vec2 spot : { d1::Vec2{ 10.0f, 5.0f }, d1::Vec2{ 12.9f, 5.0f },
                           d1::Vec2{ 7.1f, 6.9f }, d1::Vec2{ 13.0f, 7.0f } }) {
        follow.target = spot;
        follow.update(camera, 0.016f);
        const d1::Vec2 expected{ 10.0f, 5.0f };
        CHECK_NEARLY_EQ(follow.position, expected, 1e-5f);
    }
}

D1_TEST(leaving_the_deadzone_moves_the_camera_by_exactly_the_overshoot) {
    Camera camera;
    d1::gfx::Follow2DController follow;
    follow.position  = { 0.0f, 0.0f };
    follow.deadzone  = { 3.0f, 2.0f };
    follow.half_life = 0.0f;   // no easing, so the geometry is what is tested

    follow.target = { 9.0f, 0.0f };
    follow.update(camera, 0.016f);
    CHECK_NEAR(follow.position.x, 6.0, 1e-4);   // 9 - 3, so the target is on the edge
    CHECK_NEAR(follow.position.y, 0.0, 1e-6);   // and y never moved

    // The target must end up exactly on the boundary — not outside it, and not
    // dragged into the middle.
    CHECK_NEAR(follow.target.x - follow.position.x, follow.deadzone.x, 1e-4);
}

D1_TEST(leaving_diagonally_moves_both_axes_independently) {
    Camera camera;
    d1::gfx::Follow2DController follow;
    follow.position  = { 0.0f, 0.0f };
    follow.deadzone  = { 3.0f, 2.0f };
    follow.half_life = 0.0f;

    follow.target = { 8.0f, -6.0f };
    follow.update(camera, 0.016f);

    CHECK_NEAR(follow.position.x, 5.0, 1e-4);    // 8 - 3
    CHECK_NEAR(follow.position.y, -4.0, 1e-4);   // -6 + 2
}

D1_TEST(a_zero_deadzone_tracks_the_target_exactly) {
    Camera camera;
    d1::gfx::Follow2DController follow;
    follow.position  = { 4.0f, -1.0f };
    follow.deadzone  = d1::axis2::zero;
    follow.half_life = 0.0f;

    follow.target = { 20.0f, 9.0f };
    follow.update(camera, 0.016f);
    CHECK_NEARLY_EQ(follow.position, follow.target, 1e-4f);
}

D1_TEST(follow_2d_points_the_camera_at_the_plane) {
    Camera camera;
    d1::gfx::Follow2DController follow;
    follow.position   = { 7.0f, 3.0f };
    follow.half_life  = 0.0f;
    follow.target     = { 7.0f, 3.0f };
    follow.z_distance = 10.0f;
    follow.update(camera, 0.016f);

    const d1::Vec3 expected{ 7.0f, 3.0f, 10.0f };
    CHECK_NEARLY_EQ(camera.position(), expected, 1e-5f);
    CHECK_NEARLY_EQ(camera.forward(), d1::axis::forward, 1e-5f);
}

// ------------------------------------------------------------ screen shake

D1_TEST(trauma_fades_to_nothing_and_stops_there) {
    d1::gfx::ScreenShake shake;
    shake.decay_per_second = 1.0f;
    shake.add(1.0f);

    for (int i = 0; i < 60; ++i) shake.update(1.0f / 60.0f);
    CHECK_NEAR(shake.trauma, 0.0, 1e-5);

    // And it must not keep going negative, or a later knock would start in debt.
    for (int i = 0; i < 60; ++i) shake.update(1.0f / 60.0f);
    CHECK_NEAR(shake.trauma, 0.0, 1e-6);
    CHECK_GE(shake.trauma, 0.0f);
}

D1_TEST(trauma_adds_up_but_never_past_full) {
    d1::gfx::ScreenShake shake;
    shake.add(0.4f);
    shake.add(0.4f);
    CHECK_NEAR(shake.trauma, 0.8, 1e-6);

    // Two explosions at once must not shake harder than the world can take.
    shake.add(0.9f);
    CHECK_NEAR(shake.trauma, 1.0, 1e-6);
}

D1_TEST(shake_is_trauma_squared_so_small_knocks_stay_small) {
    // Scaling linearly makes every event feel the same size. Squaring is what
    // makes a small knock subtle and a big one violent.
    const auto displacement = [](float trauma) {
        Camera camera;
        d1::gfx::ScreenShake shake;
        shake.trauma = trauma;
        shake.time   = 3.3f;   // somewhere the noise is not zero
        shake.apply(camera);
        return d1::length(camera.position());
    };
    const float full = displacement(1.0f);
    REQUIRE(full > 1e-4f);
    CHECK_NEAR(displacement(0.5f) / full, 0.25, 1e-3);
    CHECK_NEAR(displacement(0.1f) / full, 0.01, 1e-3);
}

D1_TEST(no_trauma_means_the_camera_is_left_exactly_alone) {
    Camera camera;
    camera.set_position({ 3.0f, 4.0f, 5.0f });
    camera.look_at(d1::axis::zero);
    const d1::Vec3 position = camera.position();
    const d1::Quat orientation = camera.orientation();

    d1::gfx::ScreenShake shake;   // trauma is 0
    shake.apply(camera);

    CHECK_NEARLY_EQ(camera.position(), position, 1e-6f);
    CHECK(d1::same_rotation(camera.orientation(), orientation, 1e-6f));
}

D1_TEST(shake_stays_within_the_offset_it_promises) {
    // max_offset has to mean something, or tuning it is guesswork.
    Camera camera;
    d1::gfx::ScreenShake shake;
    shake.trauma     = 1.0f;
    shake.max_offset = 0.35f;

    float worst = 0.0f;
    for (int i = 0; i < 4000; ++i) {
        Camera fresh;
        shake.time = static_cast<float>(i) * 0.004f;
        shake.apply(fresh);
        worst = d1::max(worst, d1::length(fresh.position()));
    }
    // Two axes, each within max_offset, so the diagonal is the real bound.
    CHECK_LE(worst, 0.35f * 1.4143f);
    CHECK_GT(worst, 0.1f);   // and it actually moved
}

D1_TEST(the_two_shake_axes_do_not_move_together) {
    // The same noise on both axes would shake along one diagonal line instead
    // of rattling. Different seeds are what prevent it.
    Camera camera;
    d1::gfx::ScreenShake shake;
    shake.trauma = 1.0f;

    double sum     = 0.0;
    int    samples = 0;
    for (int i = 0; i < 2000; ++i) {
        Camera fresh;
        shake.time = static_cast<float>(i) * 0.004f;
        shake.apply(fresh);
        sum += static_cast<double>(fresh.position().x) * static_cast<double>(fresh.position().y);
        ++samples;
    }
    CHECK_LT(std::fabs(sum / samples), 0.02);
}

D1_TEST(shake_wanders_rather_than_jittering) {
    // Noise sampled along time, not a fresh random number per frame. Random
    // values in -1..1 land about 0.66 apart on average; this must be far below
    // that at 60 fps, which is what the 7 Hz default is chosen for.
    d1::gfx::ScreenShake shake;
    shake.trauma = 1.0f;

    float total    = 0.0f;
    float previous = 0.0f;
    const int steps = 1000;
    for (int i = 0; i < steps; ++i) {
        Camera fresh;
        shake.time = static_cast<float>(i) / 60.0f;
        shake.apply(fresh);
        const float here = fresh.position().x / shake.max_offset;
        if (i > 0) total += std::fabs(here - previous);
        previous = here;
    }
    const float average_jump = total / static_cast<float>(steps - 1);
    CHECK_LT(average_jump, 0.33f);   // half of what randomness would give
}
