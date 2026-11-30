// tests/anim/animator2d_test.cpp
//
// The animator answers with a frame number, so every claim it makes is
// checkable here with no texture, no atlas and no window.
//
// The reference below is a flip book: a counter and a direction, stepped one
// tick at a time. That is how you would write this if you had never thought of
// the modulo, and agreeing with it is worth more than agreeing with a second
// copy of the same arithmetic — which is all a test written from the
// implementation would be.

#include "d1/anim/animator2d.h"
#include "tests/test.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

using d1::anim::Animator2D;
using d1::anim::Clip;
using d1::anim::Loop;
using d1::anim::clip_duration;
using d1::anim::clip_finished;
using d1::anim::clip_frame;
using d1::anim::clip_period;

namespace {

int flip_book_frame(const Clip& clip, float elapsed) {
    if (clip.frame_count <= 1 || clip.fps <= 0.0f) return 0;
    const long long ticks =
        static_cast<long long>(std::floor(double(elapsed) * double(clip.fps)));

    int frame = 0;
    int dir   = 1;
    for (long long i = 0; i < ticks; ++i) {
        if (clip.loop == Loop::Once) {
            if (frame < clip.frame_count - 1) ++frame;
        } else if (clip.loop == Loop::Repeat) {
            ++frame;
            if (frame >= clip.frame_count) frame = 0;
        } else {
            frame += dir;
            if (frame >= clip.frame_count - 1)      { frame = clip.frame_count - 1; dir = -1; }
            else if (frame <= 0)                    { frame = 0; dir = 1; }
        }
    }
    return frame;
}

}  // namespace

D1_TEST(clip_frame_matches_a_flip_book_stepped_one_tick_at_a_time) {
    for (Loop loop : { Loop::Once, Loop::Repeat, Loop::PingPong }) {
        for (int count : { 1, 2, 3, 6, 11 }) {
            const Clip clip{ .first_frame = 0, .frame_count = count, .fps = 12.0f, .loop = loop };
            for (int i = 0; i <= 300; ++i) {
                const float elapsed = float(i) * 0.011f;
                CHECK_EQ(clip_frame(clip, elapsed), flip_book_frame(clip, elapsed));
            }
        }
    }
}

D1_TEST(every_frame_of_a_loop_gets_a_whole_interval_including_the_last) {
    // The seam the naive spelling gets wrong. Wrapping on frame_count - 1
    // gives the last frame half the screen time of the others, which reads as
    // a stutter once a second and is completely invisible in a still.
    const Clip clip{ .first_frame = 0, .frame_count = 6, .fps = 10.0f, .loop = Loop::Repeat };

    CHECK_EQ(clip_frame(clip, 0.00f), 0);
    CHECK_EQ(clip_frame(clip, 0.09f), 0);
    CHECK_EQ(clip_frame(clip, 0.10f), 1);
    CHECK_EQ(clip_frame(clip, 0.50f), 5);
    CHECK_EQ(clip_frame(clip, 0.59f), 5);   // the last frame, still
    CHECK_EQ(clip_frame(clip, 0.60f), 0);   // and only now does it wrap
}

D1_TEST(a_pingpong_round_trip_is_two_fewer_frames_than_twice_the_clip) {
    // 0 1 2 3 2 1 and back to 0 — ten steps for a six frame clip, not twelve.
    // Counting twelve holds both ends for two ticks and puts a visible hitch
    // at each turn.
    const Clip clip{ .first_frame = 0, .frame_count = 4, .fps = 10.0f, .loop = Loop::PingPong };
    const int expected[] = { 0, 1, 2, 3, 2, 1, 0, 1, 2, 3 };
    for (int i = 0; i < 10; ++i) {
        CHECK_EQ(clip_frame(clip, float(i) * 0.1f + 0.01f), expected[i]);
    }

    CHECK_NEAR(clip_duration(clip), 0.4, 1e-6);   // one pass: n frames
    CHECK_NEAR(clip_period(clip), 0.6, 1e-6);     // a round trip: 2n - 2
}

D1_TEST(a_once_clip_holds_its_last_frame_and_reports_finished) {
    const Clip clip{ .first_frame = 0, .frame_count = 4, .fps = 10.0f, .loop = Loop::Once };
    CHECK_EQ(clip_frame(clip, 0.35f), 3);
    CHECK_EQ(clip_frame(clip, 5.00f), 3);

    CHECK(!clip_finished(clip, 0.39f));
    CHECK(clip_finished(clip, 0.40f));
    CHECK(!clip_finished({ .frame_count = 4, .fps = 10.0f, .loop = Loop::Repeat }, 99.0f));
    CHECK(!clip_finished({ .frame_count = 4, .fps = 10.0f, .loop = Loop::PingPong }, 99.0f));
}

D1_TEST(a_clip_with_no_frame_rate_holds_still_rather_than_dividing_by_zero) {
    const Clip stopped{ .first_frame = 0, .frame_count = 6, .fps = 0.0f, .loop = Loop::Repeat };
    CHECK_EQ(clip_frame(stopped, 0.0f), 0);
    CHECK_EQ(clip_frame(stopped, 99.0f), 0);
    CHECK_NEAR(clip_duration(stopped), 0.0, 1e-6);

    const Clip backwards{ .first_frame = 0, .frame_count = 6, .fps = -12.0f };
    CHECK_EQ(clip_frame(backwards, 1.0f), 0);

    // A single frame is a still, whatever the loop mode says.
    const Clip still{ .first_frame = 0, .frame_count = 1, .fps = 12.0f, .loop = Loop::PingPong };
    CHECK_EQ(clip_frame(still, 3.7f), 0);
}

D1_TEST(the_frame_reported_is_the_sheet_index_not_the_clip_index) {
    Animator2D animator;
    animator.add_clip("hit", { .first_frame = 6, .frame_count = 3, .fps = 10.0f,
                               .loop = Loop::Once });
    REQUIRE(animator.play("hit"));

    CHECK_EQ(animator.local_frame(), 0);
    CHECK_EQ(animator.frame(), 6);

    animator.update(0.15f);
    CHECK_EQ(animator.local_frame(), 1);
    CHECK_EQ(animator.frame(), 7);
}

D1_TEST(playing_the_clip_that_is_already_playing_does_not_restart_it) {
    // A state machine calls play("walk") every frame. Restarting here would
    // pin the animation to frame 0 forever and look like the animator was
    // broken rather than the call site.
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
    animator.play("walk");

    animator.update(0.3f);
    const int mid = animator.local_frame();
    CHECK_GT(mid, 0);

    animator.play("walk");
    CHECK_EQ(animator.local_frame(), mid);

    // Switching away and back does restart, and so does asking for it.
    animator.add_clip("idle", { .first_frame = 9, .frame_count = 2, .fps = 4.0f });
    animator.play("idle");
    animator.play("walk");
    CHECK_EQ(animator.local_frame(), 0);
}

D1_TEST(an_unknown_clip_is_refused_and_leaves_the_current_one_alone) {
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
    animator.play("walk");
    animator.update(0.3f);
    const int mid = animator.local_frame();

    CHECK(!animator.play("nonexistent"));
    CHECK(animator.current_clip() == "walk");
    CHECK_EQ(animator.local_frame(), mid);
}

D1_TEST(adding_a_clip_twice_replaces_it_rather_than_accumulating) {
    // So that reloading a definition from a file does not pile up copies.
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
    animator.add_clip("walk", { .first_frame = 20, .frame_count = 2, .fps = 4.0f });

    CHECK_EQ(animator.clip_count(), size_t(1));
    REQUIRE(animator.clip("walk") != nullptr);
    CHECK_EQ(animator.clip("walk")->first_frame, 20);
    CHECK(animator.clip("missing") == nullptr);
}

D1_TEST(nothing_playing_reports_frame_zero_and_finished) {
    Animator2D animator;
    CHECK(!animator.playing());
    CHECK(animator.finished());
    CHECK_EQ(animator.frame(), 0);
    animator.update(1.0f);   // must not walk off the end of an empty clip list
    CHECK_EQ(animator.frame(), 0);
}

D1_TEST(a_paused_animator_does_not_move) {
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
    animator.play("walk");
    animator.update(0.2f);
    const int before = animator.local_frame();

    animator.set_paused(true);
    int fired = 0;
    animator.on_frame("walk", 4, [&] { ++fired; });
    for (int i = 0; i < 100; ++i) animator.update(1.0f / 60.0f);

    CHECK_EQ(animator.local_frame(), before);
    CHECK_EQ(fired, 0);

    animator.set_paused(false);
    animator.update(0.2f);
    CHECK_NE(animator.local_frame(), before);
}

D1_TEST(a_frame_event_fires_once_per_lap) {
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f,
                                .loop = Loop::Repeat });
    int steps = 0;
    animator.on_frame("walk", 2, [&] { ++steps; });
    animator.play("walk");

    // Half a second is one lap at 12 fps over six frames.
    for (int i = 0; i < 90; ++i) animator.update(1.0f / 60.0f);
    CHECK_EQ(steps, 3);
}

D1_TEST(an_event_on_frame_zero_fires) {
    // It does not, if the clock starts by claiming frame 0 has already been
    // visited — and frame 0 is exactly where "spawn the hitbox" tends to live.
    Animator2D animator;
    animator.add_clip("hit", { .first_frame = 0, .frame_count = 4, .fps = 10.0f,
                               .loop = Loop::Once });
    int fired = 0;
    animator.on_frame("hit", 0, [&] { ++fired; });
    animator.play("hit");

    animator.update(0.01f);
    CHECK_EQ(fired, 1);

    // And not again while it is still on that frame.
    animator.update(0.01f);
    CHECK_EQ(fired, 1);
}

D1_TEST(an_event_on_frame_zero_fires_on_every_lap_of_a_loop) {
    // Frame 0 is where the clock wrap lands, so it is the one frame whose
    // event the wrap can quietly eat. A mutation that stopped winding the step
    // counter back with the clock escaped the suite until this was here: it
    // left events on every *other* frame working, so the obvious test passed.
    Animator2D animator;
    animator.add_clip("spin", { .first_frame = 0, .frame_count = 4, .fps = 8.0f,
                                .loop = Loop::Repeat });
    int laps = 0;
    animator.on_frame("spin", 0, [&] { ++laps; });
    animator.play("spin");

    // Half a second is one lap. Three and a bit laps, in small steps.
    for (int i = 0; i < 100; ++i) animator.update(1.0f / 60.0f);
    CHECK_EQ(laps, 4);   // the one at t=0, and three wraps

    // And the last frame's event survives the wrap too.
    Animator2D other;
    other.add_clip("spin", { .first_frame = 0, .frame_count = 4, .fps = 8.0f,
                             .loop = Loop::Repeat });
    int lasts = 0;
    other.on_frame("spin", 3, [&] { ++lasts; });
    other.play("spin");
    for (int i = 0; i < 100; ++i) other.update(1.0f / 60.0f);
    CHECK_EQ(lasts, 3);
}

D1_TEST(a_steady_diet_of_big_steps_starves_no_frames_event) {
    // The wrap winds the step counter back by exactly as many steps as it took
    // off the clock. Getting that wrong is invisible at 60 fps — the two agree
    // again a frame later — and shows only when a dt is long enough to both
    // cross the wrap *and* leave steps on the far side of it. Then the frames
    // just after the wrap are quietly skipped every lap, for ever.
    //
    // A mutation that dropped the wind-back escaped a small-dt test of exactly
    // this. So: a 0.5 s loop stepped 0.7 s at a time, with an event on every
    // frame, and the question is whether they all get their turn.
    Animator2D animator;
    animator.add_clip("spin", { .first_frame = 0, .frame_count = 4, .fps = 8.0f,
                                .loop = Loop::Repeat });
    int fired[4] = {};
    for (int f = 0; f < 4; ++f) animator.on_frame("spin", f, [&, f] { ++fired[f]; });
    animator.play("spin");

    for (int i = 0; i < 12; ++i) animator.update(0.7f);

    for (int f = 0; f < 4; ++f) CHECK_GT(fired[f], 0);

    int lowest = fired[0], highest = fired[0];
    for (int f = 1; f < 4; ++f) {
        lowest  = std::min(lowest, fired[f]);
        highest = std::max(highest, fired[f]);
    }
    // No frame may be starved relative to its neighbours.
    CHECK_LE(highest - lowest, 1);
}

D1_TEST(an_absurd_elapsed_gives_a_silly_frame_rather_than_a_silly_program) {
    // Converting a double that does not fit into a long long is undefined
    // behaviour, so these have to be clamped before the cast rather than after.
    const Clip clip{ .first_frame = 0, .frame_count = 6, .fps = 12.0f, .loop = Loop::Repeat };

    const int huge = clip_frame(clip, 1.0e30f);
    CHECK_GE(huge, 0);
    CHECK_LT(huge, 6);

    const int nan_frame = clip_frame(clip, std::numeric_limits<float>::quiet_NaN());
    CHECK_EQ(nan_frame, 0);

    const int infinite = clip_frame(clip, std::numeric_limits<float>::infinity());
    CHECK_GE(infinite, 0);
    CHECK_LT(infinite, 6);

    CHECK_EQ(clip_frame(clip, -5.0f), 0);
}

D1_TEST(a_dt_that_skips_frames_still_fires_the_events_in_between) {
    // A loading hitch must not swallow a footstep — and more to the point,
    // must not swallow the event that spawns a hitbox.
    Animator2D animator;
    animator.add_clip("hit", { .first_frame = 0, .frame_count = 5, .fps = 20.0f,
                               .loop = Loop::Once });
    std::string order;
    animator.on_frame("hit", 1, [&] { order += "1"; });
    animator.on_frame("hit", 3, [&] { order += "3"; });
    animator.play("hit");

    // One step straight past both of them.
    animator.update(0.25f);
    CHECK(order == "13");
}

D1_TEST(a_hitch_longer_than_the_loop_fires_each_event_once_not_once_per_lap) {
    // Three laps arriving in one dt should leave the game having taken one
    // footstep, not six. If events spawn anything, six is a bug with
    // consequences rather than a cosmetic one.
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f,
                                .loop = Loop::Repeat });
    int steps = 0;
    animator.on_frame("walk", 2, [&] { ++steps; });
    animator.play("walk");

    animator.update(1.5f);   // three whole laps
    CHECK_EQ(steps, 1);
}

D1_TEST(events_belong_to_their_clip_and_not_to_the_animator) {
    // So that "footstep on frame 2" survives switching to another animation
    // and back, and does not fire for whatever happens to be on frame 2 of the
    // other one.
    Animator2D animator;
    animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
    animator.add_clip("idle", { .first_frame = 6, .frame_count = 6, .fps = 12.0f });
    int steps = 0;
    animator.on_frame("walk", 2, [&] { ++steps; });

    animator.play("idle");
    for (int i = 0; i < 60; ++i) animator.update(1.0f / 60.0f);
    CHECK_EQ(steps, 0);

    animator.play("walk");
    for (int i = 0; i < 30; ++i) animator.update(1.0f / 60.0f);
    CHECK_EQ(steps, 1);
}

D1_TEST(an_animation_reaches_the_same_frame_at_any_frame_rate) {
    // Whole steps at every rate, and sampled inside a frame rather than on a
    // boundary. Accumulating dt in float drifts a few ulp either way, so at
    // exactly one whole frame one rate lands at 0.9999994 and shows the
    // previous frame. That is a property of adding floats, not of the
    // animator, and asking the question there has no stable answer.
    const Clip clip{ .first_frame = 3, .frame_count = 6, .fps = 12.0f, .loop = Loop::Repeat };

    for (int thirtieths : { 7, 23, 49, 91 }) {
        int frames[3] = {};
        int at        = 0;
        for (int rate : { 30, 60, 240 }) {
            Animator2D animator;
            animator.add_clip("a", clip);
            animator.play("a");
            for (int i = 0; i < thirtieths * (rate / 30); ++i) animator.update(1.0f / float(rate));
            frames[at++] = animator.frame();
        }
        CHECK_EQ(frames[0], frames[1]);
        CHECK_EQ(frames[1], frames[2]);
    }
}

D1_TEST(a_long_running_loop_keeps_its_clock_small_enough_to_stay_accurate) {
    // Left running, `elapsed` would climb until float can no longer resolve a
    // frame boundary and the animation starts stuttering for no visible
    // reason. The wrap is what stops that, and this is the only test that can
    // see whether it happened.
    Animator2D animator;
    const Clip clip{ .first_frame = 0, .frame_count = 6, .fps = 12.0f, .loop = Loop::Repeat };
    animator.add_clip("walk", clip);
    animator.play("walk");

    for (int i = 0; i < 60 * 600; ++i) animator.update(1.0f / 60.0f);   // ten minutes

    CHECK_LT(animator.elapsed(), clip_period(clip));
    CHECK_GE(animator.local_frame(), 0);
    CHECK_LT(animator.local_frame(), 6);

    // And it is still stepping rather than stuck.
    const int before = animator.local_frame();
    animator.update(1.0f / 12.0f);
    CHECK_NE(animator.local_frame(), before);
}
