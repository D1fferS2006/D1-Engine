// tests/core/profiler_test.cpp
//
// The arithmetic was proven against injected times before any of this existed,
// which is the only way to be sure the *bookkeeping* is right rather than the
// clock being fast. Here the clock is real, so the tests are about the
// relationships between numbers rather than their values: self times must
// partition the frame, a child can never exceed its parent, and an unbalanced
// pop must not poison anything.
//
// Anything that compares against a wall-clock duration is given loose bounds on
// purpose. A machine under load can stretch a 10 ms sleep to 30 ms, and a test
// that fails on a busy afternoon teaches everyone to ignore it.

#include "d1/core/profiler.h"
#include "tests/test.h"

#include <chrono>
#include <cmath>
#include <thread>

using d1::Profiler;
using d1::ProfileScope;

namespace {

void burn(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

const ProfileScope* find(const Profiler& profiler, const char* name) {
    for (const ProfileScope& scope : profiler.scopes()) {
        if (std::string_view(scope.name) == name) return &scope;
    }
    return nullptr;
}

}  // namespace

D1_TEST(a_scopes_own_time_excludes_the_scopes_inside_it) {
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "outer");
        burn(6);
        {
            D1_PROFILE(profiler, "inner");
            burn(12);
        }
    }
    profiler.end_frame();

    const ProfileScope* outer = find(profiler, "outer");
    const ProfileScope* inner = find(profiler, "inner");
    REQUIRE(outer != nullptr);
    REQUIRE(inner != nullptr);

    // Inclusive time contains the child; self time does not. That difference is
    // the entire point of the profiler, so it is the first thing checked.
    CHECK_GT(outer->inclusive_ms, inner->inclusive_ms);
    CHECK_LT(outer->self_ms(), inner->inclusive_ms);
    CHECK_NEAR(outer->inclusive_ms - outer->child_ms, outer->self_ms(), 1e-9);
    CHECK_NEAR(outer->child_ms, inner->inclusive_ms, 1.0);

    // A leaf's own time is all of its time.
    CHECK_NEAR(inner->self_ms(), inner->inclusive_ms, 1e-9);
}

D1_TEST(the_self_times_add_up_to_the_outermost_scope) {
    // The property that makes the numbers readable. If they did not partition
    // the frame, time would be lost or double-counted and every figure in the
    // list would be suspect.
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "frame");
        burn(2);
        {
            D1_PROFILE(profiler, "a");
            burn(3);
            {
                D1_PROFILE(profiler, "a.inner");
                burn(4);
            }
        }
        {
            D1_PROFILE(profiler, "b");
            burn(3);
        }
    }
    profiler.end_frame();

    double total_self = 0.0;
    for (const ProfileScope& scope : profiler.scopes()) total_self += scope.self_ms();

    const ProfileScope* frame = find(profiler, "frame");
    REQUIRE(frame != nullptr);
    CHECK_NEAR(total_self, frame->inclusive_ms, 0.5);
}

D1_TEST(no_child_ever_outlasts_its_parent_and_no_self_time_is_negative) {
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "l0");
        for (int i = 0; i < 3; ++i) {
            D1_PROFILE(profiler, "l1");
            burn(1);
            {
                D1_PROFILE(profiler, "l2");
                burn(1);
            }
        }
    }
    profiler.end_frame();

    const ProfileScope* l0 = find(profiler, "l0");
    const ProfileScope* l1 = find(profiler, "l1");
    const ProfileScope* l2 = find(profiler, "l2");
    REQUIRE(l0 != nullptr);
    REQUIRE(l1 != nullptr);
    REQUIRE(l2 != nullptr);

    CHECK_GE(l0->inclusive_ms, l1->inclusive_ms);
    CHECK_GE(l1->inclusive_ms, l2->inclusive_ms);
    for (const ProfileScope& scope : profiler.scopes()) {
        CHECK_GE(scope.self_ms(), -1e-6);
    }
}

D1_TEST(the_same_scope_entered_twice_accumulates_rather_than_repeating) {
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "frame");
        for (int i = 0; i < 4; ++i) {
            D1_PROFILE(profiler, "step");
            burn(2);
        }
    }
    profiler.end_frame();

    // Four entries would make the list unreadable in any real frame, where a
    // scope inside a loop is the normal case.
    int steps = 0;
    for (const ProfileScope& scope : profiler.scopes()) {
        if (std::string_view(scope.name) == "step") ++steps;
    }
    CHECK_EQ(steps, 1);

    const ProfileScope* step = find(profiler, "step");
    REQUIRE(step != nullptr);
    CHECK_EQ(step->calls, 4);
    CHECK_GE(step->inclusive_ms, 6.0);   // four 2 ms sleeps, generously
}

D1_TEST(depth_records_how_deeply_nested_a_scope_was) {
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "top");
        {
            D1_PROFILE(profiler, "middle");
            {
                D1_PROFILE(profiler, "bottom");
            }
        }
    }
    profiler.end_frame();

    CHECK_EQ(find(profiler, "top")->depth, 0);
    CHECK_EQ(find(profiler, "middle")->depth, 1);
    CHECK_EQ(find(profiler, "bottom")->depth, 2);
}

D1_TEST(a_frame_starts_from_nothing) {
    // Scopes must not leak into the next frame, or a spike stays on the screen
    // forever and every later frame is a lie.
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "only_in_the_first_frame");
    }
    profiler.end_frame();
    REQUIRE_EQ(profiler.scopes().size(), size_t(1));

    profiler.begin_frame();
    profiler.end_frame();
    CHECK_EQ(profiler.scopes().size(), size_t(0));
}

D1_TEST(a_scope_left_open_is_closed_rather_than_carried_over) {
    // An early return skips a hand-written stop(). The macro prevents that, but
    // push and pop are public, so the profiler must survive it being done
    // wrong: close what is open and keep measuring.
    Profiler profiler;
    profiler.begin_frame();
    profiler.push("forgotten");
    burn(2);
    CHECK(profiler.has_open_scopes());
    profiler.end_frame();

    CHECK(!profiler.has_open_scopes());
    const ProfileScope* forgotten = find(profiler, "forgotten");
    REQUIRE(forgotten != nullptr);
    CHECK_EQ(forgotten->calls, 1);
    CHECK_GT(forgotten->inclusive_ms, 0.0f);
}

D1_TEST(a_pop_with_nothing_open_is_ignored) {
    Profiler profiler;
    profiler.begin_frame();
    profiler.pop();               // nothing to close
    {
        D1_PROFILE(profiler, "real");
        burn(2);
    }
    profiler.pop();               // one too many
    profiler.end_frame();

    const ProfileScope* real = find(profiler, "real");
    REQUIRE(real != nullptr);
    CHECK_EQ(real->calls, 1);
    CHECK_GE(real->self_ms(), 0.0);
}

D1_TEST(switching_it_off_records_nothing) {
    // Timing costs time. Being able to turn it off is how you find out whether
    // you are measuring the game or the measuring.
    Profiler profiler;
    profiler.set_enabled(false);
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "ignored");
        burn(2);
    }
    profiler.end_frame();

    CHECK_EQ(profiler.scopes().size(), size_t(0));
    // The frame is still timed — that costs two clock reads and is what the
    // plot needs.
    CHECK_GT(profiler.frame_ms(), 0.0);
}

D1_TEST(the_frame_time_covers_everything_inside_the_frame) {
    Profiler profiler;
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "work");
        burn(10);
    }
    profiler.end_frame();

    const ProfileScope* work = find(profiler, "work");
    REQUIRE(work != nullptr);
    CHECK_GE(profiler.frame_ms(), work->inclusive_ms);
    CHECK_GE(profiler.frame_ms(), 8.0);    // loose: a busy machine stretches sleeps
}

D1_TEST(the_history_fills_up_and_wraps) {
    Profiler profiler;
    const int length = static_cast<int>(Profiler::history_length);

    for (int i = 0; i < length + 5; ++i) {
        profiler.begin_frame();
        profiler.end_frame();
    }
    CHECK_EQ(profiler.history().size(), Profiler::history_length);
    CHECK_EQ(profiler.history_cursor(), 5);   // wrapped and carried on
}

D1_TEST(switching_the_profiler_off_mid_frame_does_not_hang) {
    // A console command that toggles profiling runs *inside* a frame, with
    // scopes already open. If pop() refused to act while disabled, those scopes
    // would never come off the stack and end_frame() would spin forever closing
    // them. This test exists because a mutation produced exactly that hang.
    Profiler profiler;
    profiler.begin_frame();
    profiler.push("outer");
    profiler.push("inner");

    profiler.set_enabled(false);   // what the console command does

    profiler.end_frame();          // must return, not hang
    CHECK(!profiler.has_open_scopes());

    // And it recovers: switching it back on measures normally next frame.
    profiler.set_enabled(true);
    profiler.begin_frame();
    {
        D1_PROFILE(profiler, "after");
        burn(2);
    }
    profiler.end_frame();
    CHECK(find(profiler, "after") != nullptr);
    CHECK(!profiler.has_open_scopes());
}
