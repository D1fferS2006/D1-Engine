// tests/anim/timeline_test.cpp
//
// A timeline is a clock, some spans and some moments, so all of it is
// checkable with no window.
//
// Almost every test here is about a *seam*: where one track ends and the next
// begins, what a track does before it starts, and what survives a dt large
// enough to jump over the whole thing. Those are the three rules the header
// states, and none of them is visible in a screenshot — a value left half
// animated looks like a bug somewhere else entirely.

#include "d1/anim/timeline.h"
#include "tests/test.h"

#include <string>
#include <vector>

using d1::Easing;
using d1::anim::Timeline;

D1_TEST(a_timelines_duration_is_where_the_last_thing_in_it_ends) {
    Timeline timeline;
    CHECK_NEAR(timeline.duration(), 0.0, 1e-6);

    timeline.append(0.5f, Easing::Linear, [](float) {});
    CHECK_NEAR(timeline.duration(), 0.5, 1e-6);

    // append stacks after what is already there, which is what makes a
    // sequence read as one.
    timeline.append(0.25f, Easing::Linear, [](float) {});
    CHECK_NEAR(timeline.duration(), 0.75, 1e-6);

    // add places absolutely, so this one overlaps and does not extend.
    timeline.add(0.1f, 0.2f, Easing::Linear, [](float) {});
    CHECK_NEAR(timeline.duration(), 0.75, 1e-6);

    // A callback past the end does extend it.
    timeline.at(2.0f, [] {});
    CHECK_NEAR(timeline.duration(), 2.0, 1e-6);
}

D1_TEST(wait_only_moves_where_the_next_append_lands) {
    Timeline timeline;
    timeline.append(0.5f, Easing::Linear, [](float) {});
    timeline.wait(1.0f);
    CHECK_NEAR(timeline.duration(), 1.5, 1e-6);

    float value = -1.0f;
    timeline.append(0.5f, Easing::Linear, [&](float t) { value = t; });
    CHECK_NEAR(timeline.duration(), 2.0, 1e-6);

    // A wait stores nothing, so it adds no track to step over.
    CHECK_EQ(timeline.track_count(), size_t(2));

    timeline.update(1.4f);
    CHECK_NEAR(value, -1.0, 1e-6);   // still waiting
    timeline.update(0.2f);
    CHECK_GT(value, 0.0f);           // and now going
}

D1_TEST(a_track_does_not_apply_before_it_starts) {
    // The rule that stops two sequential tracks on one value from fighting:
    // without it the second would pin the value to its own 0 for the whole
    // time the first is moving it.
    Timeline timeline;
    float    value = 5.0f;
    timeline.append(1.0f, Easing::Linear, [&](float t) { value = 100.0f * t; });
    timeline.append(1.0f, Easing::Linear, [&](float t) { value = 200.0f + t; });

    timeline.update(0.5f);
    CHECK_NEAR(value, 50.0, 1e-4);

    timeline.update(1.0f);
    CHECK_GE(value, 200.0f);
}

D1_TEST(every_track_lands_on_exactly_one) {
    Timeline timeline;
    float a = -1.0f, b = -1.0f, c = -1.0f;
    timeline.append(0.5f, Easing::OutBack, [&](float t) { a = t; });
    timeline.append(0.5f, Easing::InElastic, [&](float t) { b = t; });
    timeline.add(0.25f, 0.25f, Easing::Linear, [&](float t) { c = t; });

    for (int i = 0; i < 120; ++i) timeline.update(1.0f / 60.0f);

    // Exactly 1, not nearly 1 — a panel that stops two pixels short of where
    // it was going is the classic symptom of a track that stops being applied
    // one frame early.
    CHECK_NEAR(a, 1.0, 1e-6);
    CHECK_NEAR(b, 1.0, 1e-6);
    CHECK_NEAR(c, 1.0, 1e-6);
    CHECK(timeline.done());
}

D1_TEST(a_track_jumped_clean_over_still_lands) {
    // One enormous dt — a breakpoint, a loading hitch, a window drag — must
    // not leave a value half animated forever.
    Timeline timeline;
    float a = -1.0f, b = -1.0f;
    timeline.append(0.5f, Easing::Linear, [&](float t) { a = t; });
    timeline.append(0.5f, Easing::Linear, [&](float t) { b = t; });

    timeline.update(10.0f);

    CHECK_NEAR(a, 1.0, 1e-6);
    CHECK_NEAR(b, 1.0, 1e-6);
    CHECK(timeline.done());
}

D1_TEST(a_finished_track_stops_applying_so_it_cannot_clobber_the_next) {
    // Counting the calls, because "applied once at 1 and then never again" is
    // not visible in the value.
    Timeline timeline;
    int calls = 0;
    timeline.append(0.5f, Easing::Linear, [&](float) { ++calls; });

    for (int i = 0; i < 10; ++i) timeline.update(0.1f);
    const int at_end = calls;

    for (int i = 0; i < 10; ++i) timeline.update(0.1f);
    CHECK_EQ(calls, at_end);
}

D1_TEST(a_callback_fires_once) {
    Timeline timeline;
    int fired = 0;
    timeline.at(0.5f, [&] { ++fired; });

    for (int i = 0; i < 60; ++i) timeline.update(1.0f / 60.0f);
    CHECK_EQ(fired, 1);
}

D1_TEST(callbacks_inside_one_step_fire_in_time_order) {
    // Added out of order on purpose: they are kept sorted by when they happen,
    // not by when they were written, because a big dt fires several at once
    // and "the order they were added" is meaningless to a player.
    Timeline timeline;
    std::vector<std::string> order;
    timeline.at(0.9f, [&] { order.push_back("late"); });
    timeline.at(0.1f, [&] { order.push_back("early"); });
    timeline.at(0.5f, [&] { order.push_back("middle"); });

    timeline.update(10.0f);

    REQUIRE_EQ(order.size(), size_t(3));
    CHECK(order[0] == "early");
    CHECK(order[1] == "middle");
    CHECK(order[2] == "late");
}

D1_TEST(two_callbacks_at_the_same_moment_keep_the_order_they_were_given) {
    Timeline timeline;
    std::vector<std::string> order;
    timeline.at(0.5f, [&] { order.push_back("first"); });
    timeline.at(0.5f, [&] { order.push_back("second"); });

    timeline.update(1.0f);

    REQUIRE_EQ(order.size(), size_t(2));
    CHECK(order[0] == "first");
    CHECK(order[1] == "second");
}

D1_TEST(restart_re_arms_every_track_and_every_callback) {
    Timeline timeline;
    int   fired = 0;
    int   applied = 0;
    float value = -1.0f;
    timeline.append(0.5f, Easing::Linear, [&](float t) { value = t; ++applied; });
    timeline.at(0.25f, [&] { ++fired; });

    timeline.update(10.0f);
    CHECK_EQ(fired, 1);
    CHECK(timeline.done());

    timeline.restart();
    CHECK_NEAR(timeline.time(), 0.0, 1e-6);
    CHECK(!timeline.done());

    // Put the value somewhere the track has to move it back from. Checking it
    // is 1 afterwards proves nothing on its own — it was already 1 from the
    // first run, so a restart that re-armed nothing would pass. A mutation
    // that removed the re-arm escaped the suite until this was here.
    value = -1.0f;
    const int applied_before = applied;

    timeline.update(10.0f);
    CHECK_EQ(fired, 2);
    CHECK_GT(applied, applied_before);
    CHECK_NEAR(value, 1.0, 1e-6);
    CHECK(timeline.done());
}

D1_TEST(finish_lands_everything_including_callbacks_not_yet_reached) {
    // What a "skip the cutscene" button does. If it only moved the clock, half
    // the state the cutscene was setting up would never happen.
    Timeline timeline;
    int   fired = 0;
    float value = -1.0f;
    timeline.append(2.0f, Easing::Linear, [&](float t) { value = t; });
    timeline.at(1.5f, [&] { ++fired; });

    timeline.update(0.1f);
    CHECK_EQ(fired, 0);

    timeline.finish();
    CHECK_EQ(fired, 1);
    CHECK_NEAR(value, 1.0, 1e-6);
    CHECK(timeline.done());
}

D1_TEST(a_zero_length_track_applies_once_at_one) {
    // Useful for a state change sitting in the middle of a sequence.
    Timeline timeline;
    int   calls = 0;
    float got   = -1.0f;
    timeline.append(0.0f, Easing::Linear, [&](float t) { ++calls; got = t; });

    timeline.update(0.1f);
    CHECK_EQ(calls, 1);
    CHECK_NEAR(got, 1.0, 1e-6);

    timeline.update(0.1f);
    CHECK_EQ(calls, 1);
}

D1_TEST(an_empty_timeline_is_already_done_and_does_not_mind_being_run) {
    Timeline timeline;
    CHECK(timeline.done());
    timeline.update(1.0f);
    CHECK(timeline.done());
    CHECK_EQ(timeline.track_count(), size_t(0));
}

D1_TEST(a_null_function_is_refused_rather_than_stored) {
    // A default-constructed std::function would throw when called, which in an
    // engine with exceptions switched off means going straight to std::abort.
    Timeline timeline;
    timeline.append(1.0f, Easing::Linear, nullptr);
    timeline.at(0.5f, nullptr);
    CHECK_EQ(timeline.track_count(), size_t(0));
    CHECK_EQ(timeline.callback_count(), size_t(0));
    timeline.update(2.0f);   // would abort if either had been kept
}

D1_TEST(a_negative_step_does_not_rewind_the_clock) {
    // Un-firing a callback is not a thing this can do, so pretending to rewind
    // would be worse than refusing.
    Timeline timeline;
    int fired = 0;
    timeline.at(0.5f, [&] { ++fired; });

    timeline.update(1.0f);
    CHECK_EQ(fired, 1);

    timeline.update(-5.0f);
    CHECK_NEAR(timeline.time(), 1.0, 1e-6);
    CHECK_EQ(fired, 1);
}

D1_TEST(clear_empties_it_and_puts_the_clock_back) {
    Timeline timeline;
    timeline.append(1.0f, Easing::Linear, [](float) {});
    timeline.at(0.5f, [] {});
    timeline.update(0.5f);

    timeline.clear();
    CHECK_EQ(timeline.track_count(), size_t(0));
    CHECK_EQ(timeline.callback_count(), size_t(0));
    CHECK_NEAR(timeline.time(), 0.0, 1e-6);
    CHECK_NEAR(timeline.duration(), 0.0, 1e-6);
}
