// tests/math/easing_test.cpp
//
// Easing curves are judged by eye, but they still have properties worth
// pinning: every one is exact at both ends, most never go backwards, and the
// two that deliberately leave 0..1 must leave it in the right direction.

#include "d1/math/easing.h"
#include "tests/test.h"

#include <string>

using namespace d1;

D1_TEST(easing_every_curve_is_exact_at_both_ends) {
    // A tween that stops at 0.9998 never finishes, and the bug is maddening to
    // find because it looks like the animation is just slow.
    for (int i = 0; i < int(Easing::Count); ++i) {
        const Easing curve = Easing(i);
        CHECK_NEAR(ease(curve, 0.0f), 0.0f, 1e-5);
        CHECK_NEAR(ease(curve, 1.0f), 1.0f, 1e-5);
    }
}

D1_TEST(easing_saturates_out_of_range_input) {
    // A frame timer will hand over a t slightly past 1. Elastic and back would
    // produce something wild from that, so ease() clamps first.
    for (int i = 0; i < int(Easing::Count); ++i) {
        const Easing curve = Easing(i);
        CHECK_EQ(ease(curve, 2.0f), ease(curve, 1.0f));
        CHECK_EQ(ease(curve, -1.0f), ease(curve, 0.0f));
    }
}

D1_TEST(easing_only_back_and_elastic_leave_the_unit_range) {
    for (int i = 0; i < int(Easing::Count); ++i) {
        const Easing curve = Easing(i);
        const bool may_overshoot = i >= int(Easing::InBack) && i <= int(Easing::InOutElastic);
        if (may_overshoot) continue;

        for (int step = 0; step <= 200; ++step) {
            const float value = ease(curve, float(step) / 200.0f);
            CHECK_GE(value, -1e-4f);
            CHECK_LE(value, 1.0f + 1e-4f);
        }
    }
}

D1_TEST(easing_the_plain_curves_never_go_backwards) {
    // Anything that is not back or elastic should be monotonic: progress that
    // reverses reads as a glitch rather than as style.
    for (Easing curve : { Easing::Linear, Easing::InQuad, Easing::OutQuad, Easing::InOutQuad,
                          Easing::InCubic, Easing::OutCubic, Easing::InOutCubic,
                          Easing::InQuart, Easing::OutQuart, Easing::InQuint, Easing::OutQuint,
                          Easing::InSine, Easing::OutSine, Easing::InOutSine,
                          Easing::InExpo, Easing::OutExpo, Easing::InOutExpo,
                          Easing::InCirc, Easing::OutCirc, Easing::InOutCirc,
                          Easing::Smoothstep, Easing::Smootherstep }) {
        float previous = -1.0f;
        for (int step = 0; step <= 200; ++step) {
            const float value = ease(curve, float(step) / 200.0f);
            CHECK_GE(value, previous - 1e-5f);
            previous = value;
        }
    }
}

D1_TEST(easing_in_and_out_are_mirror_images) {
    // ease_out is ease_in run backwards. If a family ever stops satisfying
    // this, one of the two has a typo in it.
    for (int step = 0; step <= 40; ++step) {
        const float t = float(step) / 40.0f;
        CHECK_NEAR(ease_out_quad(t), 1.0f - ease_in_quad(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_cubic(t), 1.0f - ease_in_cubic(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_quart(t), 1.0f - ease_in_quart(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_quint(t), 1.0f - ease_in_quint(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_sine(t), 1.0f - ease_in_sine(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_circ(t), 1.0f - ease_in_circ(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_back(t), 1.0f - ease_in_back(1.0f - t), 1e-5);
        CHECK_NEAR(ease_out_bounce(t), 1.0f - ease_in_bounce(1.0f - t), 1e-5);
    }
}

D1_TEST(easing_in_is_slow_first_and_out_is_slow_last) {
    // The defining property of the two shapes, and the check that would catch
    // them being swapped.
    for (float t : { 0.1f, 0.2f, 0.3f }) {
        CHECK_LT(ease_in_cubic(t), t);   // behind a straight line early
        CHECK_GT(ease_out_cubic(t), t);  // ahead of it early
    }
    for (float t : { 0.7f, 0.8f, 0.9f }) {
        CHECK_LT(ease_in_cubic(t), t);
        CHECK_GT(ease_out_cubic(t), t);
    }
    // In-out is symmetric about the middle and passes through it.
    CHECK_NEAR(ease_in_out_cubic(0.5f), 0.5f, 1e-5);
    CHECK_NEAR(ease_in_out_quad(0.5f), 0.5f, 1e-5);
    CHECK_NEAR(ease_in_out_sine(0.5f), 0.5f, 1e-5);
}

D1_TEST(easing_back_and_elastic_overshoot_in_the_right_direction) {
    // An "in" curve winds up *backwards* before setting off; an "out" curve
    // overshoots the target and settles back. Getting these the wrong way round
    // is the one mistake here that still looks plausible in motion.
    float lowest = 1.0f;
    float highest = 0.0f;
    for (int step = 0; step <= 1000; ++step) {
        const float t = float(step) / 1000.0f;
        lowest = min(lowest, ease_in_elastic(t));
        highest = max(highest, ease_out_elastic(t));
    }
    CHECK_LT(lowest, -0.3f);    // measured: about -0.37
    CHECK_GT(highest, 1.3f);    // measured: about +1.37

    lowest = 1.0f;
    highest = 0.0f;
    for (int step = 0; step <= 1000; ++step) {
        const float t = float(step) / 1000.0f;
        lowest = min(lowest, ease_in_back(t));
        highest = max(highest, ease_out_back(t));
    }
    CHECK_LT(lowest, -0.05f);   // measured: about -0.10
    CHECK_GT(highest, 1.05f);   // measured: about +1.10
}

D1_TEST(easing_bounce_actually_bounces) {
    // Four diminishing hops means the value turns around at least three times
    // on the way up.
    int turns = 0;
    float previous = ease_out_bounce(0.0f);
    bool rising = true;
    for (int step = 1; step <= 400; ++step) {
        const float value = ease_out_bounce(float(step) / 400.0f);
        const bool now_rising = value > previous;
        if (now_rising != rising) ++turns;
        rising = now_rising;
        previous = value;
    }
    CHECK_GE(turns, 5);
}

D1_TEST(easing_smootherstep_is_flatter_than_smoothstep) {
    // Perlin's curve has zero curvature at the ends as well as zero slope,
    // which is why noise uses it: smoothstep's kink shows as faint grid lines.
    CHECK_LT(smootherstep(0.1f), smoothstep(0.0f, 1.0f, 0.1f));
    CHECK_GT(smootherstep(0.9f), smoothstep(0.0f, 1.0f, 0.9f));
    CHECK_NEAR(smootherstep(0.5f), 0.5f, 1e-6);
    CHECK_EQ(smootherstep(0.0f), 0.0f);
    CHECK_EQ(smootherstep(1.0f), 1.0f);
    CHECK_EQ(smootherstep(-3.0f), 0.0f);  // saturates
    CHECK_EQ(smootherstep(3.0f), 1.0f);
}

D1_TEST(easing_every_enum_value_has_a_name_and_a_curve) {
    // A tool listing the curves reads this table, so a gap in it is a gap in
    // the tool.
    for (int i = 0; i < int(Easing::Count); ++i) {
        CHECK_NE(std::string(name_of(Easing(i))), std::string("unknown"));
    }
    CHECK_EQ(std::string(name_of(Easing::OutBack)), std::string("out-back"));
    // The dispatcher and the direct call must agree.
    for (int step = 0; step <= 20; ++step) {
        const float t = float(step) / 20.0f;
        CHECK_NEAR(ease(Easing::OutElastic, t), ease_out_elastic(t), 1e-6);
        CHECK_NEAR(ease(Easing::InOutBounce, t), ease_in_out_bounce(t), 1e-6);
    }
}
