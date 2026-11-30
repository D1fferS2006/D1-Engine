// d1/core/profiler.h
//
// What it does: times named pieces of a frame, nested, and tells you afterwards
// where the frame went.
//
// Why it exists: "the game is slow" is not a fact anybody can act on. A frame
// time going from 6 ms to 19 ms is a fact, and knowing that 11 of those 19 are
// inside one named scope is the whole of the work. Guessing which part is slow
// has an unusually bad hit rate — the answer is regularly somewhere nobody
// would have looked, which is exactly why measuring beats reasoning here.
//
// The number that matters is **self time**: how long a scope took *not
// counting* the scopes nested inside it. Inclusive time is easy to read and
// nearly useless, because every outer scope contains everything and they all
// look equally guilty. Self times partition the frame — they add up to the
// whole — so the biggest one is genuinely the thing to look at. That property
// was proven arithmetically before this was written, including twenty levels
// deep and with unbalanced pushes and pops.
//
// How to use it:
//
//     profiler.begin_frame();
//     {
//         D1_PROFILE(profiler, "physics");
//         step_the_world();            // and anything nested inside gets its own
//     }
//     profiler.end_frame();
//
// The macro is RAII, so a scope closes at its closing brace whatever happens —
// including an early return, which is the usual way a hand-written stop() gets
// missed.
//
// **No ImGui and no window.** This is the measuring; drawing it is
// platform/debug_ui.h's job. That split is what lets all of the arithmetic be
// tested with no context at all, and it means a headless tool or a test can use
// the profiler too.
//
// It is not a sampling profiler and will not tell you anything about a function
// you did not name. For finding which of *your* systems is slow that is the
// right trade; for finding a hot loop inside one of them, use perf.

#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace d1 {

struct ProfileScope {
    const char* name  = "";
    int         depth = 0;   // how deeply nested it was the first time it appeared
    int         calls = 0;   // times entered this frame
    double      inclusive_ms = 0.0;   // this scope and everything inside it
    double      child_ms     = 0.0;   // just the part spent in nested scopes

    // What this scope itself cost. The one to sort by: these add up to the
    // frame, so the largest really is the biggest single cost.
    double self_ms() const { return inclusive_ms - child_ms; }
};

class Profiler {
public:
    // How many past frame times are kept for plotting.
    static constexpr size_t history_length = 180;

    void begin_frame();
    void end_frame();

    // Prefer D1_PROFILE below — these are what it calls, and calling them by
    // hand means an early return can skip the pop.
    void push(const char* name);
    void pop();

    // This frame's scopes, in the order they were first entered.
    std::span<const ProfileScope> scopes() const { return scopes_; }

    // The last completed frame, in milliseconds.
    double frame_ms() const { return frame_ms_; }

    // A rolling window of frame times, oldest first, for a plot. `cursor` is
    // where the next one will be written, which is what ImGui::PlotLines wants
    // so the graph does not appear to jump when it wraps.
    std::span<const float> history() const { return history_; }
    int                    history_cursor() const { return history_cursor_; }

    // Switched off, push and pop do nothing at all and cost a branch. Timing
    // has a cost of its own, and being able to turn it off is how you find out
    // whether you are measuring the game or the measuring.
    void set_enabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }

    // True while a scope is open — which it should never be between frames.
    // end_frame() closes any that were left, so this is for noticing rather
    // than for recovering.
    bool has_open_scopes() const { return !open_.empty(); }

private:
    struct OpenScope {
        size_t index;
        double start_seconds;
    };

    std::vector<ProfileScope> scopes_;
    std::vector<OpenScope>    open_;

    std::vector<float> history_ = std::vector<float>(history_length, 0.0f);
    int                history_cursor_ = 0;

    double frame_start_seconds_ = 0.0;
    double frame_ms_            = 0.0;
    bool   enabled_             = true;
    bool   in_frame_            = false;
};

// Times from here to the closing brace. Needs a name that lives as long as the
// frame, which a string literal does.
class ProfileTimer {
public:
    ProfileTimer(Profiler& profiler, const char* name) : profiler_(profiler) {
        profiler_.push(name);
    }
    ~ProfileTimer() { profiler_.pop(); }

    ProfileTimer(const ProfileTimer&)            = delete;
    ProfileTimer& operator=(const ProfileTimer&) = delete;

private:
    Profiler& profiler_;
};

// The profiler is passed in rather than being a global. A global would make
// this shorter and would also mean two of them can never exist, which a test
// and a tool both want.
#define D1_PROFILE_JOIN2(a, b) a##b
#define D1_PROFILE_JOIN(a, b)  D1_PROFILE_JOIN2(a, b)
#define D1_PROFILE(profiler, name) \
    ::d1::ProfileTimer D1_PROFILE_JOIN(d1_profile_, __LINE__)((profiler), (name))

}  // namespace d1
