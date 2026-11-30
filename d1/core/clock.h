// d1/core/clock.h
//
// What it does: measures time, and splits a frame's real elapsed time into
// fixed-size simulation steps.
//
// Why it exists: physics must advance in constant-size steps or it behaves
// differently on different machines — the same jump is higher on a fast PC.
// Rendering, meanwhile, should happen as often as the screen allows. FrameTimer
// is the standard reconciliation of those two facts.
//
// How it connects: game/App will drive this. The loop it is built for reads:
//
//     timer.begin_frame();
//     while (timer.step_fixed()) world.update(timer.fixed_dt());
//     render(timer.alpha());
//
// alpha() is how far between the last two simulation steps the current moment
// falls, so rendering can interpolate and look smooth even at 60 Hz physics.

#pragma once

namespace d1 {

// Monotonic seconds from an arbitrary origin. Only differences are meaningful.
// Monotonic means it never jumps backwards, which wall-clock time does when
// the system clock is corrected.
double now_seconds();

// A stopwatch.
class Clock {
public:
    Clock() : start_(now_seconds()) {}

    double elapsed() const { return now_seconds() - start_; }
    void   reset()         { start_ = now_seconds(); }
    double restart()       { const double e = elapsed(); reset(); return e; }

private:
    double start_;
};

class FrameTimer {
public:
    explicit FrameTimer(double fixed_dt = 1.0 / 60.0);

    // Call once at the top of each frame.
    void begin_frame();

    double delta() const { return delta_; }  // real seconds since last frame
    double total() const { return total_; }  // seconds since construction
    double fps()   const { return fps_; }    // averaged over ~half a second

    // Call in a while loop. Returns true while another fixed step is owed.
    bool   step_fixed();
    double fixed_dt() const { return fixed_dt_; }

    // 0..1 — how far the current moment sits between simulation steps.
    double alpha() const { return accumulator_ / fixed_dt_; }

private:
    // If a frame takes longer than this — a breakpoint, dragging the window —
    // the extra time is discarded rather than turned into a burst of catch-up
    // steps, which would make the stall worse. This is the "spiral of death"
    // every fixed-timestep loop has to defend against.
    static constexpr double max_delta = 0.25;

    double fixed_dt_;
    double last_        = 0.0;
    double delta_       = 0.0;
    double total_       = 0.0;
    double accumulator_ = 0.0;
    double fps_         = 0.0;
    double fps_accum_   = 0.0;
    int    fps_frames_  = 0;
};

}  // namespace d1
