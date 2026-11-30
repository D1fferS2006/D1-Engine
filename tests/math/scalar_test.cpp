// tests/math/scalar_test.cpp
//
// The small helpers. Cheap to test and cheap to get subtly wrong — wrap() with
// a negative input and damp() being frame-rate dependent are both classics.

#include "d1/math/scalar.h"
#include "tests/test.h"

using namespace d1;

D1_TEST(scalar_degrees_and_radians_round_trip) {
    CHECK_NEAR(radians(180.0f), pi, 1e-6);
    CHECK_NEAR(degrees(pi), 180.0f, 1e-4);
    CHECK_NEAR(degrees(radians(37.5f)), 37.5f, 1e-4);
    CHECK_NEAR(tau, 2.0f * pi, 1e-6);
}

D1_TEST(scalar_clamp_and_saturate) {
    CHECK_EQ(clamp(5.0f, 0.0f, 10.0f), 5.0f);
    CHECK_EQ(clamp(-3.0f, 0.0f, 10.0f), 0.0f);
    CHECK_EQ(clamp(99.0f, 0.0f, 10.0f), 10.0f);
    CHECK_EQ(saturate(1.7f), 1.0f);
    CHECK_EQ(saturate(-0.2f), 0.0f);
    CHECK_EQ(saturate(0.4f), 0.4f);
}

D1_TEST(scalar_lerp_hits_both_ends_exactly) {
    CHECK_EQ(lerp(2.0f, 8.0f, 0.0f), 2.0f);
    // Exact, not merely close. An animation that stops at 0.9999 of the way
    // there never finishes, and the bug is maddening to find.
    CHECK_EQ(lerp(2.0f, 8.0f, 1.0f), 8.0f);
    CHECK_EQ(lerp(2.0f, 8.0f, 0.5f), 5.0f);
    CHECK_EQ(lerp(2.0f, 8.0f, 2.0f), 14.0f);  // extrapolates, deliberately
}

D1_TEST(scalar_inverse_lerp_undoes_lerp) {
    CHECK_NEAR(inverse_lerp(2.0f, 8.0f, 5.0f), 0.5f, 1e-6);
    CHECK_NEAR(inverse_lerp(2.0f, 8.0f, lerp(2.0f, 8.0f, 0.37f)), 0.37f, 1e-6);
    // A zero-width range has no answer; it must not divide by zero.
    CHECK_EQ(inverse_lerp(3.0f, 3.0f, 3.0f), 0.0f);
}

D1_TEST(scalar_remap) {
    CHECK_NEAR(remap(5.0f, 0.0f, 10.0f, 100.0f, 200.0f), 150.0f, 1e-4);
    CHECK_NEAR(remap(0.0f, 0.0f, 10.0f, 100.0f, 200.0f), 100.0f, 1e-4);
    CHECK_NEAR(remap(-1.0f, -1.0f, 1.0f, 0.0f, 1.0f), 0.0f, 1e-6);
}

D1_TEST(scalar_smoothstep_is_flat_at_both_ends) {
    CHECK_EQ(smoothstep(0.0f, 1.0f, 0.0f), 0.0f);
    CHECK_EQ(smoothstep(0.0f, 1.0f, 1.0f), 1.0f);
    CHECK_NEAR(smoothstep(0.0f, 1.0f, 0.5f), 0.5f, 1e-6);
    CHECK_EQ(smoothstep(0.0f, 1.0f, -5.0f), 0.0f);  // clamps rather than extrapolating
    CHECK_EQ(smoothstep(0.0f, 1.0f, 5.0f), 1.0f);

    // Flat at the ends means it moves less than a straight line would there,
    // and more in the middle. That is the whole reason to use it.
    CHECK_LT(smoothstep(0.0f, 1.0f, 0.1f), 0.1f);
    CHECK_GT(smoothstep(0.0f, 1.0f, 0.9f), 0.9f);
}

D1_TEST(scalar_wrap_handles_negatives) {
    CHECK_NEAR(wrap(370.0f, 0.0f, 360.0f), 10.0f, 1e-3);
    // fmod alone gives -10 here, which is the bug this function exists to avoid.
    CHECK_NEAR(wrap(-10.0f, 0.0f, 360.0f), 350.0f, 1e-3);
    CHECK_NEAR(wrap(-730.0f, 0.0f, 360.0f), 350.0f, 1e-3);
    CHECK_NEAR(wrap(5.0f, 0.0f, 360.0f), 5.0f, 1e-3);
    CHECK_NEAR(wrap(-0.5f, -1.0f, 1.0f), -0.5f, 1e-5);
    CHECK_EQ(wrap(5.0f, 2.0f, 2.0f), 2.0f);  // empty range, no divide by zero
}

D1_TEST(scalar_angle_difference_takes_the_short_way) {
    // 350 degrees to 10 degrees is a 20 degree turn right, not 340 left.
    CHECK_NEAR(angle_difference(radians(350.0f), radians(10.0f)), radians(20.0f), 1e-4);
    CHECK_NEAR(angle_difference(radians(10.0f), radians(350.0f)), radians(-20.0f), 1e-4);
    CHECK_NEAR(angle_difference(0.0f, 0.0f), 0.0f, 1e-6);
    // Never reports more than half a turn.
    for (float a = -10.0f; a < 10.0f; a += 0.37f)
        for (float b = -10.0f; b < 10.0f; b += 0.53f)
            CHECK_LE(std::fabs(angle_difference(a, b)), pi + 1e-5f);
}

D1_TEST(scalar_move_toward_lands_exactly) {
    CHECK_EQ(move_toward(0.0f, 10.0f, 3.0f), 3.0f);
    CHECK_EQ(move_toward(0.0f, 10.0f, 100.0f), 10.0f);  // does not overshoot
    CHECK_EQ(move_toward(10.0f, 0.0f, 3.0f), 7.0f);
    CHECK_EQ(move_toward(5.0f, 5.0f, 1.0f), 5.0f);
}

D1_TEST(scalar_damp_is_frame_rate_independent) {
    // The whole point. Taking one big step or many small ones over the same
    // amount of real time must arrive at the same place, or the game feels
    // different on a faster machine.
    const float half_life = 0.25f;
    const float total_time = 1.0f;

    float one_step = damp(0.0f, 100.0f, half_life, total_time);

    float many_steps = 0.0f;
    const int steps = 240;
    for (int i = 0; i < steps; ++i)
        many_steps = damp(many_steps, 100.0f, half_life, total_time / steps);

    CHECK_NEAR(one_step, many_steps, 1e-3);

    // And the half-life must mean what it says: half the gap left after one.
    CHECK_NEAR(damp(0.0f, 100.0f, 0.25f, 0.25f), 50.0f, 1e-3);
    CHECK_EQ(damp(3.0f, 9.0f, 0.0f, 0.016f), 9.0f);  // zero half-life snaps
}

D1_TEST(scalar_nearly_equal_and_sign) {
    CHECK(nearly_equal(0.1f + 0.2f, 0.3f));   // the classic that == fails
    CHECK(!nearly_equal(0.3f, 0.4f));
    CHECK(nearly_zero(0.0f));
    CHECK(!nearly_zero(0.1f));

    CHECK_EQ(sign(3.2f), 1.0f);
    CHECK_EQ(sign(-0.1f), -1.0f);
    CHECK_EQ(sign(0.0f), 0.0f);
    CHECK_EQ(square(-4.0f), 16.0f);
    CHECK_EQ(min(2.0f, 7.0f), 2.0f);
    CHECK_EQ(max(2.0f, 7.0f), 7.0f);
}
