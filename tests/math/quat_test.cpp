// tests/math/quat_test.cpp
//
// Rotations are the easiest part of a maths library to get subtly wrong, and
// the hardest to notice: a sign error looks like a model facing the wrong way,
// three systems later. These tests pin down the conventions.

#include "d1/math/quat.h"
#include "tests/test.h"

using namespace d1;

D1_TEST(quat_default_is_the_identity) {
    CHECK_EQ(Quat{}, quat_identity);
    CHECK_EQ(rotate(Quat{}, Vec3{7, -2, 3}), (Vec3{7, -2, 3}));
    CHECK_NEAR(angle_of(quat_identity), 0.0f, 1e-5);
}

D1_TEST(quat_axis_rotations_follow_the_right_hand_rule) {
    // These four lines *are* the engine's rotation convention. If any of them
    // has to change, everything built on top of it changes with it.
    CHECK_NEARLY_EQ(rotate(quat_from_axis_y(half_pi), axis::forward), axis::left, 1e-5f);
    CHECK_NEARLY_EQ(rotate(quat_from_axis_x(half_pi), axis::forward), axis::up, 1e-5f);
    CHECK_NEARLY_EQ(rotate(quat_from_axis_z(half_pi), axis::right), axis::up, 1e-5f);
    CHECK_NEARLY_EQ(rotate(quat_from_axis_y(2.0f * pi), axis::forward), axis::forward, 1e-4f);
}

D1_TEST(quat_rotation_preserves_length) {
    const Vec3 v{3, -4, 5};
    const Quat q = quat_from_euler(0.3f, 0.7f, -0.4f);
    CHECK_NEAR(length(rotate(q, v)), length(v), 1e-4);
    // And angles between vectors, which is the same statement said differently.
    const Vec3 w{1, 2, -0.5f};
    CHECK_NEAR(angle_between(rotate(q, v), rotate(q, w)), angle_between(v, w), 1e-4);
}

D1_TEST(quat_multiply_applies_the_right_hand_side_first) {
    const Quat ry = quat_from_axis_y(half_pi);
    const Quat rx = quat_from_axis_x(half_pi);
    CHECK_NEARLY_EQ(rotate(ry * rx, axis::forward),
                    rotate(ry, rotate(rx, axis::forward)), 1e-5f);
    // Order matters — this is the check that catches a transposed convention.
    CHECK(!nearly_equal(rotate(ry * rx, axis::forward), rotate(rx * ry, axis::forward), 1e-3f));
}

D1_TEST(quat_conjugate_and_inverse_undo_a_rotation) {
    const Quat q = quat_from_euler(0.9f, -0.2f, 1.4f);
    const Vec3 v{1, 2, 3};
    CHECK_NEARLY_EQ(rotate(conjugate(q), rotate(q, v)), v, 1e-5f);
    CHECK_NEARLY_EQ(rotate(inverse(q), rotate(q, v)), v, 1e-5f);
    CHECK(same_rotation(q * conjugate(q), quat_identity));

    // A quaternion that has drifted off unit length still yields a usable
    // opposite rotation. conjugate() alone would not: it would come back three
    // times too long and rotate() would quietly scale the vector by nine.
    const Quat drifted = q * 3.0f;
    CHECK_NEAR(length(inverse(drifted)), 1.0f, 1e-5);
    CHECK_NEARLY_EQ(rotate(inverse(drifted), rotate(normalize(drifted), v)), v, 1e-4f);
}

D1_TEST(quat_negation_is_the_same_rotation) {
    // q and -q describe the same turn. Anything comparing rotations has to
    // know that, which is what same_rotation is for.
    const Quat q = quat_from_euler(0.4f, 1.1f, -0.6f);
    CHECK(same_rotation(q, -q));
    CHECK(!nearly_equal(q, -q, 1e-3f));
    CHECK_NEARLY_EQ(rotate(q, Vec3{1, 2, 3}), rotate(-q, Vec3{1, 2, 3}), 1e-5f);
}

D1_TEST(quat_euler_round_trips_away_from_the_poles) {
    const float angles[] = { -1.2f, -0.4f, 0.0f, 0.3f, 1.1f };
    for (float p : angles)
        for (float y : angles)
            for (float r : angles)
                CHECK_NEARLY_EQ(quat_to_euler(quat_from_euler(p, y, r)), (Vec3{p, y, r}), 1e-4f);
}

D1_TEST(quat_euler_at_the_poles_still_gives_the_same_rotation) {
    // Straight up or straight down is gimbal lock: yaw and roll become the same
    // axis and only their sum survives. The euler numbers that come back are
    // therefore *not* the ones that went in — but the rotation they describe
    // must still be identical.
    for (float pitch : { half_pi, -half_pi })
        for (float yaw : { -2.0f, 0.0f, 2.9f })
            for (float roll : { -1.5f, 0.0f, 2.2f }) {
                const Quat original = quat_from_euler(pitch, yaw, roll);
                CHECK(same_rotation(quat_from_euler(quat_to_euler(original)), original, 1e-4f));
            }
}

D1_TEST(quat_look_rotation_faces_the_direction_given) {
    const Vec3 directions[] = { {0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0},
                                {0, 1, 0},  {0, -1, 0}, {1, 1, 1}, {-2, 0.5f, 3} };
    for (Vec3 d : directions) {
        const Vec3 wanted = normalize(d);
        CHECK_NEARLY_EQ(forward_of(quat_look_rotation(wanted)), wanted, 1e-4f);
    }
    // Straight up and straight down have no unique answer — `up` is parallel to
    // the direction — but they must still face the right way rather than
    // producing a NaN.
    CHECK_NEARLY_EQ(forward_of(quat_look_rotation(axis::up)), axis::up, 1e-4f);
    CHECK_NEARLY_EQ(forward_of(quat_look_rotation(axis::down)), axis::down, 1e-4f);
    CHECK_EQ(quat_look_rotation(Vec3{}), quat_identity);
}

D1_TEST(quat_look_rotation_keeps_up_upright) {
    CHECK_NEARLY_EQ(up_of(quat_look_rotation(axis::right)), axis::up, 1e-4f);
    CHECK_NEARLY_EQ(right_of(quat_look_rotation(axis::forward)), axis::right, 1e-4f);
}

D1_TEST(quat_from_to_maps_one_direction_onto_another) {
    const Vec3 directions[] = { {0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0},
                                {0, 1, 0},  {0, -1, 0}, {1, 1, 1}, {-2, 0.5f, 3} };
    for (Vec3 a : directions)
        for (Vec3 b : directions)
            CHECK_NEARLY_EQ(rotate(quat_from_to(normalize(a), normalize(b)), normalize(a)),
                            normalize(b), 1e-4f);

    // Exactly opposite directions have no shortest arc — every half-turn about
    // a perpendicular axis works — so this is the case that produces NaN in a
    // naive implementation.
    CHECK_NEARLY_EQ(rotate(quat_from_to(axis::up, axis::down), axis::up), axis::down, 1e-4f);
    CHECK_EQ(quat_from_to(axis::up, axis::up), quat_identity);
}

D1_TEST(quat_slerp_endpoints_and_speed) {
    const Quat from = quat_identity;
    const Quat to = quat_from_axis_y(half_pi);

    CHECK(same_rotation(slerp(from, to, 0.0f), from));
    CHECK(same_rotation(slerp(from, to, 1.0f), to));
    CHECK_NEAR(angle_of(slerp(from, to, 0.5f)), half_pi * 0.5f, 1e-4);
    CHECK_NEAR(length(slerp(from, to, 0.37f)), 1.0f, 1e-5);

    // Constant speed is what separates slerp from nlerp: equal steps in t must
    // cover equal angles.
    for (int i = 0; i < 10; ++i) {
        const float t0 = float(i) * 0.1f;
        CHECK_NEAR(angle_between(slerp(from, to, t0), slerp(from, to, t0 + 0.1f)),
                   half_pi * 0.1f, 1e-3);
    }
}

D1_TEST(quat_slerp_takes_the_short_path) {
    // -to is the same rotation as to, but the naive blend between them goes
    // the long way round — three quarters of a turn instead of a quarter.
    const Quat from = quat_identity;
    const Quat to = quat_from_axis_y(half_pi);
    CHECK_NEAR(angle_of(slerp(from, -to, 0.5f)), half_pi * 0.5f, 1e-4);
    CHECK_NEAR(angle_of(nlerp(from, -to, 0.5f)), half_pi * 0.5f, 1e-4);
}

D1_TEST(quat_slerp_survives_nearly_identical_inputs) {
    // The formula divides by sin(angle), which goes to zero here. Without the
    // fallback this is a division by almost nothing.
    const Quat a = quat_from_axis_y(1.0f);
    const Quat b = quat_from_axis_y(1.0f + 1e-7f);
    CHECK_NEAR(length(slerp(a, b, 0.5f)), 1.0f, 1e-5);
    CHECK(same_rotation(slerp(a, b, 0.5f), a, 1e-4f));
}

D1_TEST(quat_rotate_toward_clamps_then_lands) {
    const Quat from = quat_identity;
    const Quat to = quat_from_axis_y(half_pi);

    CHECK_NEAR(angle_between(from, rotate_toward(from, to, radians(30.0f))),
               radians(30.0f), 1e-4);
    // Given more than enough, it lands exactly rather than overshooting.
    CHECK(same_rotation(rotate_toward(from, to, radians(200.0f)), to));
}

D1_TEST(quat_normalize_of_a_degenerate_quat_is_the_identity) {
    CHECK_EQ(normalize(Quat{0, 0, 0, 0}), quat_identity);
    CHECK_EQ(inverse(Quat{0, 0, 0, 0}), quat_identity);
}

D1_TEST(quat_formats_for_logging) {
    CHECK_EQ(std::format("{}", quat_identity), "(0, 0, 0, 1)");
}
