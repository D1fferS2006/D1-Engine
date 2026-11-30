#include "d1/core/clock.h"

#include <chrono>

namespace d1 {

double now_seconds() {
    // Named SteadyClock rather than Clock because d1::Clock is the stopwatch
    // declared next door, and having the name mean something different inside
    // this one file is how a reader loses ten minutes.
    using SteadyClock = std::chrono::steady_clock;
    static const SteadyClock::time_point origin = SteadyClock::now();
    return std::chrono::duration<double>(SteadyClock::now() - origin).count();
}

FrameTimer::FrameTimer(double fixed_dt)
    : fixed_dt_(fixed_dt), last_(now_seconds()) {}

void FrameTimer::begin_frame() {
    const double now = now_seconds();
    delta_ = now - last_;
    last_  = now;

    if (delta_ > max_delta) delta_ = max_delta;

    total_       += delta_;
    accumulator_ += delta_;

    fps_accum_ += delta_;
    ++fps_frames_;
    if (fps_accum_ >= 0.5) {
        fps_        = fps_frames_ / fps_accum_;
        fps_accum_  = 0.0;
        fps_frames_ = 0;
    }
}

bool FrameTimer::step_fixed() {
    if (accumulator_ < fixed_dt_) return false;
    accumulator_ -= fixed_dt_;
    return true;
}

}  // namespace d1
