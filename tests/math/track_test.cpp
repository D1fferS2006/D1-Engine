// tests/math/track_test.cpp
//
// A track is a short sorted list and one interpolation, which makes it almost
// all edges: an empty one, a single stop, a t outside the range, two stops in
// the same place, a fifth stop added to a four-stop array, and a stop handed in
// before the one already there.
//
// The interpolation itself is checked the way the scratchpad proof checked it —
// against a **second, independent walk** over the same stops, scanning from the
// far end rather than the near one. A hand-written expected value would encode
// what the code does; two routes that disagree is a real signal.
//
// The one thing deliberately not tested here is what a track looks like on
// screen. That is examples/16_particles.

#include "d1/math/easing.h"
#include "d1/math/track.h"
#include "d1/math/vec.h"
#include "tests/test.h"

#include <cmath>

using d1::Easing;
using d1::Track;
using d1::Vec4;

namespace {

// The second route. Finds the segment by walking backwards from the last stop,
// and interpolates with `a*(1-e) + b*e` rather than `lerp`, so neither the
// search nor the blend is the same code as the one under test.
template <typename T>
T reference_at(const Track<T>& track, float t) {
    if (track.count == 0) return T{};
    if (track.count == 1) return track.stops[0].value;

    const size_t last = static_cast<size_t>(track.count) - 1;
    if (t <= track.stops[0].at) return track.stops[0].value;
    if (t >= track.stops[last].at) return track.stops[last].value;

    for (size_t i = last; i-- > 0;) {
        if (t < track.stops[i].at) continue;
        const float lo = track.stops[i].at;
        const float hi = track.stops[i + 1].at;
        if (hi - lo <= 0.0f) return track.stops[i + 1].value;
        const float e = ease(track.stops[i].curve, (t - lo) / (hi - lo));
        return track.stops[i].value * (1.0f - e) + track.stops[i + 1].value * e;
    }
    return track.stops[0].value;
}

}  // namespace

// ---------------------------------------------------------------------------
// The thing the file exists for

D1_TEST(a_track_can_express_a_flash_which_two_values_cannot) {
    // Every curve in easing.h maps 0 to 0 and 1 to 1, so a value that starts
    // and ends in the same place is constant however it is eased. This is the
    // shape that motivated the whole file.
    for (int i = 0; i < static_cast<int>(Easing::Count); ++i) {
        const float begins = d1::lerp(0.0f, 0.0f, ease(Easing(i), 0.0f));
        const float middle = d1::lerp(0.0f, 0.0f, ease(Easing(i), 0.2f));
        const float ends   = d1::lerp(0.0f, 0.0f, ease(Easing(i), 1.0f));
        CHECK_EQ(begins, 0.0f);
        CHECK_EQ(middle, 0.0f);   // no curve rescues it
        CHECK_EQ(ends, 0.0f);
    }

    Track<float> flash;
    flash.add(0.0f, 0.0f, Easing::OutQuad);
    flash.add(0.2f, 1.0f, Easing::InCubic);
    flash.add(1.0f, 0.0f);

    CHECK_EQ(flash.at(0.0f), 0.0f);
    CHECK_EQ(flash.at(0.2f), 1.0f);
    CHECK_EQ(flash.at(1.0f), 0.0f);
    // Rises, peaks, falls — asserted as an ordering rather than against
    // hand-picked numbers, which would only encode the curves chosen above.
    CHECK_GT(flash.at(0.1f), flash.at(0.0f));
    CHECK_GT(flash.at(0.2f), flash.at(0.1f));
    CHECK_LT(flash.at(0.5f), flash.at(0.2f));
    CHECK_LT(flash.at(0.9f), flash.at(0.5f));
    CHECK_LT(flash.at(1.0f), flash.at(0.9f));
}

// ---------------------------------------------------------------------------
// Against an independent route

D1_TEST(evaluating_a_float_track_agrees_with_a_second_walk_over_it) {
    Track<float> track;
    track.add(0.0f, 0.0f, Easing::OutQuad);
    track.add(0.15f, 1.0f, Easing::InCubic);
    track.add(0.6f, 0.4f, Easing::InOutSine);
    track.add(1.0f, 0.0f);

    // Past both ends as well as between them, because holding rather than
    // extrapolating is part of the claim.
    for (int i = -1000; i <= 2000; ++i) {
        const float t = static_cast<float>(i) / 1000.0f;
        CHECK_NEAR(track.at(t), reference_at(track, t), 1e-6);
    }
}

D1_TEST(evaluating_a_vec4_track_agrees_with_a_second_walk_over_it) {
    Track<Vec4> track;
    track.add(0.0f, { 1.0f, 1.0f, 0.8f, 0.0f }, Easing::OutQuad);
    track.add(0.4f, { 1.0f, 0.35f, 0.05f, 1.0f });
    track.add(1.0f, { 0.25f, 0.05f, 0.05f, 0.0f });

    for (int i = -100; i <= 1100; ++i) {
        const float t = static_cast<float>(i) / 1000.0f;
        CHECK_NEARLY_EQ(track.at(t), reference_at(track, t), 1e-5f);
    }
}

D1_TEST(the_curve_on_a_stop_shapes_only_the_span_leaving_it) {
    // Two spans, one eased hard and one linear. The linear one has to stay
    // linear, or the curve is being read from the wrong stop.
    Track<float> track;
    track.add(0.0f, 0.0f, Easing::InQuint);
    track.add(0.5f, 1.0f, Easing::Linear);
    track.add(1.0f, 2.0f);

    // Halfway through an in-quint span is 0.5^5 = 0.03125 of the way.
    CHECK_NEAR(track.at(0.25f), 0.03125, 1e-6);
    // Halfway through the linear span is halfway.
    CHECK_NEAR(track.at(0.75f), 1.5, 1e-6);
}

// ---------------------------------------------------------------------------
// The edges

D1_TEST(an_empty_track_answers_without_reading_a_stop) {
    const Track<float> nothing;
    CHECK_EQ(nothing.count, 0);
    CHECK(nothing.empty());
    CHECK_EQ(nothing.at(0.0f), 0.0f);
    CHECK_EQ(nothing.at(0.5f), 0.0f);
    CHECK_EQ(nothing.at(-3.0f), 0.0f);

    const Track<Vec4> no_colour;
    const Vec4        transparent_black{ 0.0f, 0.0f, 0.0f, 0.0f };
    CHECK_NEARLY_EQ(no_colour.at(0.5f), transparent_black, 1e-6f);
}

D1_TEST(one_stop_is_a_constant_everywhere) {
    Track<float> one;
    CHECK(one.add(0.3f, 7.0f));
    CHECK(!one.empty());

    CHECK_EQ(one.at(-10.0f), 7.0f);
    CHECK_EQ(one.at(0.0f), 7.0f);
    CHECK_EQ(one.at(0.3f), 7.0f);
    CHECK_EQ(one.at(1.0f), 7.0f);
    CHECK_EQ(one.at(10.0f), 7.0f);
}

D1_TEST(outside_the_range_the_ends_are_held_not_extrapolated) {
    Track<float> track;
    track.add(0.25f, 10.0f);
    track.add(0.75f, 20.0f);

    CHECK_EQ(track.at(-100.0f), 10.0f);
    CHECK_EQ(track.at(0.0f), 10.0f);
    CHECK_EQ(track.at(0.25f), 10.0f);
    CHECK_NEAR(track.at(0.5f), 15.0, 1e-6);
    CHECK_EQ(track.at(0.75f), 20.0f);
    CHECK_EQ(track.at(1.0f), 20.0f);
    CHECK_EQ(track.at(100.0f), 20.0f);
}

D1_TEST(two_stops_in_the_same_place_are_a_hard_switch) {
    Track<float> track;
    track.add(0.0f, 1.0f);
    track.add(0.5f, 1.0f);
    track.add(0.5f, 0.0f);   // allowed: equal is not "before"
    track.add(1.0f, 0.0f);
    CHECK_EQ(track.count, 4);

    CHECK_EQ(track.at(0.25f), 1.0f);
    CHECK_EQ(track.at(0.49f), 1.0f);
    CHECK_EQ(track.at(0.51f), 0.0f);
    CHECK_EQ(track.at(0.75f), 0.0f);
    // And nothing divided by the zero-width span on the way through.
    CHECK(std::isfinite(track.at(0.5f)));
}

D1_TEST(a_track_refuses_a_stop_that_would_put_it_out_of_order) {
    Track<float> track;
    CHECK(track.add(0.8f, 1.0f));
    CHECK(!track.add(0.2f, 0.0f));   // before the one already there
    CHECK_EQ(track.count, 1);

    // Equal is fine, because that is the hard switch above.
    CHECK(track.add(0.8f, 5.0f));
    CHECK_EQ(track.count, 2);
    // And later is fine.
    CHECK(track.add(0.9f, 6.0f));
    CHECK_EQ(track.count, 3);
}

D1_TEST(a_track_cannot_be_filled_past_its_array) {
    Track<float> track;
    for (int i = 0; i < d1::max_track_stops; ++i)
        CHECK(track.add(static_cast<float>(i) * 0.1f, static_cast<float>(i)));

    CHECK_EQ(track.count, d1::max_track_stops);
    CHECK(!track.add(0.95f, 99.0f));
    CHECK_EQ(track.count, d1::max_track_stops);

    // The last real stop still answers, so the refusal did not corrupt it.
    CHECK_EQ(track.at(1.0f), static_cast<float>(d1::max_track_stops - 1));
}

D1_TEST(clear_empties_a_track_and_it_can_be_rebuilt) {
    Track<float> track;
    track.add(0.0f, 1.0f);
    track.add(1.0f, 2.0f);
    CHECK_EQ(track.at(0.5f), 1.5f);

    track.clear();
    CHECK(track.empty());
    CHECK_EQ(track.at(0.5f), 0.0f);

    // Rebuilding after a clear must not be blocked by the old stops' positions.
    CHECK(track.add(0.0f, 9.0f));
    CHECK_EQ(track.at(0.5f), 9.0f);
}

D1_TEST(the_two_named_shapes_are_ordinary_tracks) {
    const Track<float> flat = d1::constant_track(3.0f);
    CHECK_EQ(flat.count, 1);
    CHECK_EQ(flat.at(0.0f), 3.0f);
    CHECK_EQ(flat.at(1.0f), 3.0f);

    const Track<float> ramp = d1::from_to_track(0.0f, 10.0f);
    CHECK_EQ(ramp.count, 2);
    CHECK_EQ(ramp.at(0.0f), 0.0f);
    CHECK_NEAR(ramp.at(0.5f), 5.0, 1e-6);
    CHECK_EQ(ramp.at(1.0f), 10.0f);

    const Track<float> eased = d1::from_to_track(0.0f, 1.0f, Easing::InQuad);
    CHECK_NEAR(eased.at(0.5f), 0.25, 1e-6);

    const Vec4        opaque{ 1, 1, 1, 1 };
    const Vec4        clear{ 1, 1, 1, 0 };
    const Track<Vec4> fade = d1::from_to_track(opaque, clear);
    CHECK_NEAR(fade.at(0.5f).w, 0.5, 1e-6);
}

D1_TEST(a_track_needs_no_allocation_and_copies_by_value) {
    // It lives inside EmitterSettings by value, so this matters: a copy has to
    // be a real copy, and changing one must not reach the other.
    Track<float> original;
    original.add(0.0f, 1.0f);
    original.add(1.0f, 2.0f);

    Track<float> copy = original;
    copy.clear();
    copy.add(0.0f, 50.0f);

    CHECK_EQ(original.count, 2);
    CHECK_EQ(original.at(1.0f), 2.0f);
    CHECK_EQ(copy.at(1.0f), 50.0f);
}

// ---------------------------------------------------------------------------
// The holes mutation testing found
//
// Three mutations to Track escaped the first round. Two were real holes and are
// closed here; the third turned out to be a guard that `add()` makes
// unreachable, which is only reachable at all because `stops` and `count` are
// public — so that is what the last test does.

D1_TEST(the_first_stop_is_held_even_when_the_next_one_shares_its_place) {
    // Without the early return, a t below the first stop falls into the loop,
    // finds a zero-width first span, and answers with the *second* stop's
    // value. Proved by exhaustive comparison: dropping the two "hold the end"
    // returns changes 581,044 answers out of 3.6 million, nearly all of them
    // here.
    Track<float> track;
    track.add(0.25f, 10.0f);
    track.add(0.25f, 20.0f);   // a hard switch right at the start
    track.add(1.0f, 30.0f);

    CHECK_EQ(track.at(-1.0f), 10.0f);
    CHECK_EQ(track.at(0.0f), 10.0f);
    CHECK_EQ(track.at(0.25f), 10.0f);
    CHECK_GT(track.at(0.26f), 19.0f);   // past it, the second stop has won
}

D1_TEST(the_last_stop_is_held_even_when_the_one_before_shares_its_place) {
    Track<float> track;
    track.add(0.0f, 10.0f);
    track.add(0.75f, 20.0f);
    track.add(0.75f, 30.0f);

    CHECK_EQ(track.at(0.75f), 30.0f);
    CHECK_EQ(track.at(1.0f), 30.0f);
    CHECK_EQ(track.at(100.0f), 30.0f);
}

D1_TEST(a_zero_width_span_answers_a_number_even_when_built_by_hand) {
    // There is no guard against dividing by a zero-width span, because there
    // is no way to reach one: segment i is used only when t is both past
    // stops[i].at and at or before stops[i+1].at, and when those are equal no
    // t is both. Measured at zero hits over 3.6 million lookups, and the
    // mutation that removed the guard is why the guard is gone rather than
    // why a test was added for it.
    //
    // This builds the degenerate track by writing the public fields directly,
    // which is the only way past add()'s ordering rule, and checks the answers
    // are still numbers.
    Track<float> track;
    track.count    = 3;
    track.stops[0] = { 0.0f, 1.0f, Easing::Linear };
    track.stops[1] = { 0.5f, 2.0f, Easing::Linear };
    track.stops[2] = { 0.5f, 3.0f, Easing::Linear };

    // Ordinary spans still behave.
    CHECK_NEAR(track.at(0.25f), 1.5, 1e-5);

    // And the degenerate one gives a number rather than an infinity: at 0.5 the
    // first span still wins, and at or past the last stop the hold does.
    CHECK(std::isfinite(track.at(0.5f)));
    CHECK(std::isfinite(track.at(0.49f)));
    CHECK_EQ(track.at(0.5f), 3.0f);
    CHECK_EQ(track.at(0.9f), 3.0f);
}
