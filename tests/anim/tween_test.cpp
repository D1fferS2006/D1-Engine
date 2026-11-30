// tests/anim/tween_test.cpp
//
// A tween is a clock, a curve and two endpoints, so all of it is checkable
// here: no window, no scene, no allocation.
//
// The awkward parts are all in tween_progress() — the delay, the wrap, the
// bounce, a duration of zero — which is why that is a free function over plain
// numbers rather than a method on a template. The miniature reference below is
// what the throwaway proof used: it walks the clock forward and folds at each
// end, which is the *shape* of the thing rather than a formula for it, so
// agreeing with it means more than agreeing with itself.

#include "d1/anim/tween.h"
#include "tests/test.h"

#include <cmath>

using d1::Easing;
using d1::Vec2;
using d1::anim::Loop;
using d1::anim::Tween;
using d1::anim::tween_done;
using d1::anim::tween_progress;

namespace {

// Progress by accumulation rather than by modular arithmetic.
double walked_progress(double elapsed, double duration, double delay, Loop loop) {
    const double time = elapsed - delay;
    if (time <= 0.0) return 0.0;
    if (duration <= 0.0) return 1.0;
    if (loop == Loop::Once) return time / duration > 1.0 ? 1.0 : time / duration;

    const double step = duration / 2048.0;
    double       at   = 0.0;
    double       dir  = 1.0;
    for (double t = 0.0; t + step <= time + 1e-12; t += step) {
        at += dir * step / duration;
        if (loop == Loop::Repeat) {
            if (at >= 1.0) at -= 1.0;
        } else {
            if (at >= 1.0) { at = 1.0 - (at - 1.0); dir = -1.0; }
            if (at <= 0.0) { at = -at; dir = 1.0; }
        }
    }
    return at;
}

}  // namespace

D1_TEST(tween_progress_matches_a_clock_walked_forward) {
    struct Case { Loop loop; float duration; float delay; };
    const Case cases[] = {
        { Loop::Once, 2.0f, 0.0f },
        { Loop::Once, 2.0f, 0.5f },
        { Loop::Repeat, 1.5f, 0.0f },
        { Loop::PingPong, 1.0f, 0.0f },
        { Loop::PingPong, 1.0f, 0.25f },
    };

    for (const Case& c : cases) {
        for (int i = 0; i <= 120; ++i) {
            const double elapsed = double(i) * 0.037;
            CHECK_NEAR(tween_progress(float(elapsed), c.duration, c.delay, c.loop),
                       walked_progress(elapsed, c.duration, c.delay, c.loop), 2e-3);
        }
    }
}

D1_TEST(a_tween_starts_at_zero_and_a_once_tween_stays_at_one) {
    CHECK_NEAR(tween_progress(0.0f, 1.0f, 0.0f, Loop::Once), 0.0, 1e-6);
    CHECK_NEAR(tween_progress(0.5f, 1.0f, 0.0f, Loop::Once), 0.5, 1e-6);
    CHECK_NEAR(tween_progress(1.0f, 1.0f, 0.0f, Loop::Once), 1.0, 1e-6);
    CHECK_NEAR(tween_progress(9.0f, 1.0f, 0.0f, Loop::Once), 1.0, 1e-6);
}

D1_TEST(a_repeating_tween_wraps_to_the_start_rather_than_the_end) {
    // The end and the beginning are the same place when something repeats, so
    // one lap reads 0. Returning 1 would hold the final value for two frames
    // every lap, which is a stutter you can see and cannot find.
    CHECK_NEAR(tween_progress(1.0f, 1.0f, 0.0f, Loop::Repeat), 0.0, 1e-6);
    CHECK_NEAR(tween_progress(1.25f, 1.0f, 0.0f, Loop::Repeat), 0.25, 1e-6);
    CHECK_NEAR(tween_progress(7.5f, 1.0f, 0.0f, Loop::Repeat), 0.5, 1e-5);
}

D1_TEST(a_pingpong_tween_turns_at_one_and_comes_back) {
    CHECK_NEAR(tween_progress(0.5f, 1.0f, 0.0f, Loop::PingPong), 0.5, 1e-6);
    CHECK_NEAR(tween_progress(1.0f, 1.0f, 0.0f, Loop::PingPong), 1.0, 1e-6);
    CHECK_NEAR(tween_progress(1.5f, 1.0f, 0.0f, Loop::PingPong), 0.5, 1e-6);
    // A round trip is two durations, which is the thing about PingPong that
    // surprises people reading a duration off a data file.
    CHECK_NEAR(tween_progress(2.0f, 1.0f, 0.0f, Loop::PingPong), 0.0, 1e-6);
    CHECK_NEAR(tween_progress(2.5f, 1.0f, 0.0f, Loop::PingPong), 0.5, 1e-6);
}

D1_TEST(a_delay_holds_a_tween_at_the_start) {
    CHECK_NEAR(tween_progress(0.0f, 1.0f, 0.5f, Loop::Once), 0.0, 1e-6);
    CHECK_NEAR(tween_progress(0.49f, 1.0f, 0.5f, Loop::Once), 0.0, 1e-6);
    CHECK_NEAR(tween_progress(0.5f, 1.0f, 0.5f, Loop::Once), 0.0, 1e-6);
    CHECK_NEAR(tween_progress(1.0f, 1.0f, 0.5f, Loop::Once), 0.5, 1e-6);
    CHECK_NEAR(tween_progress(1.5f, 1.0f, 0.5f, Loop::Once), 1.0, 1e-6);

    // And it delays the finish by exactly as much.
    CHECK(!tween_done(1.0f, 1.0f, 0.5f, Loop::Once));
    CHECK(tween_done(1.5f, 1.0f, 0.5f, Loop::Once));
}

D1_TEST(a_duration_of_zero_arrives_rather_than_dividing_by_zero) {
    // Asking for an instant tween from a data file is reasonable; a crash is
    // not, and neither is a NaN that spreads into a position.
    CHECK_NEAR(tween_progress(0.0f, 0.0f, 0.0f, Loop::Once), 1.0, 1e-6);
    CHECK_NEAR(tween_progress(5.0f, 0.0f, 0.0f, Loop::Repeat), 1.0, 1e-6);
    CHECK_NEAR(tween_progress(5.0f, -3.0f, 0.0f, Loop::PingPong), 1.0, 1e-6);

    Tween<float> instant{ .from = 2.0f, .to = 9.0f, .duration = 0.0f, .curve = Easing::Linear };
    CHECK_NEAR(instant.value(), 9.0, 1e-5);
    CHECK(instant.done());
}

D1_TEST(only_a_once_tween_is_ever_done) {
    CHECK(!tween_done(0.5f, 1.0f, 0.0f, Loop::Once));
    CHECK(tween_done(1.0f, 1.0f, 0.0f, Loop::Once));
    CHECK(tween_done(99.0f, 1.0f, 0.0f, Loop::Once));

    // The other two are asking to run until something stops them.
    CHECK(!tween_done(99.0f, 1.0f, 0.0f, Loop::Repeat));
    CHECK(!tween_done(99.0f, 1.0f, 0.0f, Loop::PingPong));
}

D1_TEST(the_default_tween_eases_out_rather_than_running_linearly) {
    // Almost everything a player sees should arrive gently, so the default
    // curve is OutCubic. A default that looks cheap is a default nobody
    // benefits from — and the reference says so, which means something here
    // has to hold it to that.
    Tween<float> tween{ .from = 0.0f, .to = 1.0f, .duration = 1.0f };
    tween.update(0.5f);

    // Half the time, well past half the distance.
    CHECK_GT(tween.value(), 0.8f);
    CHECK_LT(tween.value(), 1.0f);
    CHECK_NEAR(tween.progress(), 0.5, 1e-6);

    // And the other defaults, which the reference also states.
    CHECK(tween.loop == Loop::Once);
    CHECK_NEAR(tween.delay, 0.0, 1e-6);
    CHECK_NEAR(tween.duration, 1.0, 1e-6);
}

D1_TEST(a_tween_interpolates_between_its_own_endpoints) {
    Tween<float> tween{ .from = 10.0f, .to = 20.0f, .duration = 2.0f, .curve = Easing::Linear };
    CHECK_NEAR(tween.value(), 10.0, 1e-5);

    tween.update(1.0f);
    CHECK_NEAR(tween.progress(), 0.5, 1e-5);
    CHECK_NEAR(tween.value(), 15.0, 1e-5);

    tween.update(1.0f);
    CHECK_NEAR(tween.value(), 20.0, 1e-5);
    CHECK(tween.done());
}

D1_TEST(a_tween_works_on_a_vector_as_well_as_a_number) {
    Tween<Vec2> tween{ .from = { 0.0f, 100.0f }, .to = { 50.0f, 0.0f }, .duration = 1.0f,
                       .curve = Easing::Linear };
    tween.update(0.5f);
    CHECK_NEAR(tween.value().x, 25.0, 1e-4);
    CHECK_NEAR(tween.value().y, 50.0, 1e-4);
}

D1_TEST(the_curve_is_applied_to_the_progress_and_not_to_the_clock) {
    Tween<float> tween{ .from = 0.0f, .to = 1.0f, .duration = 1.0f, .curve = Easing::InQuad };
    tween.update(0.5f);
    // Raw progress is linear in time; the curve only reshapes what the value
    // does with it.
    CHECK_NEAR(tween.progress(), 0.5, 1e-5);
    CHECK_NEAR(tween.eased(), 0.25, 1e-5);
    CHECK_NEAR(tween.value(), 0.25, 1e-5);
}

D1_TEST(restart_and_finish_move_the_clock_to_each_end) {
    Tween<float> tween{ .from = 0.0f, .to = 8.0f, .duration = 1.0f, .delay = 0.5f,
                        .curve = Easing::Linear };
    tween.update(0.75f);
    CHECK_GT(tween.value(), 0.0f);

    tween.restart();
    CHECK_NEAR(tween.elapsed, 0.0, 1e-6);
    CHECK_NEAR(tween.value(), 0.0, 1e-5);
    CHECK(!tween.done());

    // finish() has to clear the delay as well as the duration, or a delayed
    // tween that was skipped never actually arrives.
    tween.finish();
    CHECK(tween.done());
    CHECK_NEAR(tween.value(), 8.0, 1e-5);
}

D1_TEST(a_tween_cannot_be_pushed_before_its_own_start) {
    // A negative elapsed would make `delay` mean something else entirely, so
    // time is clamped rather than the argument being rejected.
    Tween<float> tween{ .from = 0.0f, .to = 1.0f, .duration = 1.0f, .curve = Easing::Linear };
    tween.update(0.25f);
    tween.update(-10.0f);
    CHECK_NEAR(tween.elapsed, 0.0, 1e-6);
    CHECK_NEAR(tween.value(), 0.0, 1e-5);
}

D1_TEST(a_tween_reaches_the_same_value_at_any_frame_rate) {
    // The property that makes an animation look the same on a 144 Hz monitor
    // and a 30 fps laptop. Whole steps at every rate, so each is simulating
    // the same wall-clock time rather than a shorter one.
    for (int thirtieths : { 9, 24 }) {
        float values[3] = {};
        int   at        = 0;
        for (int rate : { 30, 60, 240 }) {
            Tween<float> tween{ .from = 0.0f, .to = 100.0f, .duration = 1.0f,
                                .curve = Easing::OutCubic };
            for (int i = 0; i < thirtieths * (rate / 30); ++i) tween.update(1.0f / float(rate));
            values[at++] = tween.value();
        }
        CHECK_NEAR(values[0], values[1], 1e-2);
        CHECK_NEAR(values[1], values[2], 1e-2);
    }
}
