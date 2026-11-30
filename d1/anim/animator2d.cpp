#include "d1/anim/animator2d.h"

#include "d1/math/scalar.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace d1::anim {
namespace {

// How many frame ticks pass before the sequence repeats itself exactly.
//
// For PingPong this is **2 * frame_count - 2**, not 2 * frame_count: a six
// frame bounce is 0 1 2 3 4 5 4 3 2 1 and then 0 again, which is ten steps.
// Counting twelve would hold both ends for two ticks and give the animation a
// visible hitch at each turn.
long long steps_per_period(const Clip& clip) {
    if (clip.frame_count <= 1) return 1;
    if (clip.loop == Loop::PingPong) return 2LL * clip.frame_count - 2;
    return clip.frame_count;
}

// Which frame of the clip a given tick shows.
int frame_at_step(const Clip& clip, long long step) {
    if (clip.frame_count <= 1) return 0;
    if (step < 0) return 0;

    switch (clip.loop) {
        case Loop::Once:
            return static_cast<int>(std::min(step, static_cast<long long>(clip.frame_count) - 1));
        case Loop::Repeat:
            return static_cast<int>(step % clip.frame_count);
        case Loop::PingPong: {
            const long long period = steps_per_period(clip);
            const long long k      = step % period;
            return static_cast<int>(k < clip.frame_count ? k : period - k);
        }
    }
    return 0;
}

// Which tick the clock has reached.
//
// The guard is not about frame rates or negative time, though it catches both.
// Those two were guarded separately at first and neither line could be made to
// fail: this *multiplies* by fps, so zero gives tick zero on its own, and a
// negative tick is frame 0 once frame_at_step() clamps it.
//
// What it is actually for is the cast. Converting a double that does not fit
// into a long long is undefined behaviour, so an absurd `elapsed` — a corrupt
// save, a clock read before it was set, a NaN from a division nobody checked —
// would not give a silly frame, it would give a silly program. Clamping before
// the cast turns all of that into a frame number. `!(ticks > 0.0)` rather than
// `ticks <= 0.0` because NaN compares false against everything, and NaN is the
// one of these most likely to actually arrive.
long long step_at(const Clip& clip, float elapsed) {
    const double ticks = double(elapsed) * double(clip.fps);
    if (!(ticks > 0.0)) return 0;

    // Far past any real animation, and far inside what a long long holds.
    constexpr double cap = 1.0e15;
    return static_cast<long long>(std::floor(ticks < cap ? ticks : cap));
}

}  // namespace

// ---------------------------------------------------------------- decisions

int clip_frame(const Clip& clip, float elapsed) {
    // A frame rate of zero holds the first frame rather than dividing by it.
    if (clip.fps <= 0.0f) return 0;
    return frame_at_step(clip, step_at(clip, elapsed));
}

float clip_duration(const Clip& clip) {
    if (clip.fps <= 0.0f || clip.frame_count <= 0) return 0.0f;
    return static_cast<float>(clip.frame_count) / clip.fps;
}

float clip_period(const Clip& clip) {
    if (clip.fps <= 0.0f || clip.frame_count <= 0) return 0.0f;
    return static_cast<float>(steps_per_period(clip)) / clip.fps;
}

bool clip_finished(const Clip& clip, float elapsed) {
    if (clip.loop != Loop::Once) return false;
    const float duration = clip_duration(clip);
    // A clip with no duration — no frames, or no frame rate — has nothing left
    // to play, so it is finished rather than stuck.
    if (duration <= 0.0f) return true;
    return elapsed >= duration;
}

// ---------------------------------------------------------------- the player

int Animator2D::find(std::string_view name) const {
    for (size_t i = 0; i < clips_.size(); ++i) {
        if (clips_[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

void Animator2D::add_clip(std::string_view name, const Clip& clip) {
    const int existing = find(name);
    if (existing >= 0) {
        clips_[static_cast<size_t>(existing)].clip = clip;
        return;
    }
    clips_.push_back({ std::string(name), clip });
}

const Clip* Animator2D::clip(std::string_view name) const {
    const int index = find(name);
    return index >= 0 ? &clips_[static_cast<size_t>(index)].clip : nullptr;
}

bool Animator2D::play(std::string_view name) {
    const int index = find(name);
    if (index < 0) return false;

    // Already playing it: leave the clock alone. A state machine calls play()
    // with the same name every frame, and restarting here would pin the
    // animation to frame 0 and look like the animator was broken.
    if (index == current_) return true;

    current_ = index;
    restart();
    return true;
}

void Animator2D::restart() {
    elapsed_ = 0.0f;
    // -1 rather than 0, so the first update() counts frame 0 as newly entered
    // and fires its events. Starting at 0 would silently skip every event on
    // the first frame of every clip, which is exactly where "spawn the
    // hitbox" tends to live.
    last_step_ = -1;
}

void Animator2D::on_frame(std::string_view clip_name, int frame, FrameEvent event) {
    if (!event) return;
    events_.push_back({ std::string(clip_name), frame, std::move(event) });
}

void Animator2D::fire_events(long long from_step, long long to_step) {
    if (current_ < 0) return;
    const Named& named = clips_[static_cast<size_t>(current_)];

    for (long long step = from_step + 1; step <= to_step; ++step) {
        const int frame = frame_at_step(named.clip, step);
        for (const Event& event : events_) {
            if (event.frame == frame && event.name == named.name) event.fire();
        }
    }
}

void Animator2D::update(float dt) {
    if (current_ < 0 || paused_ || dt <= 0.0f) return;

    const Clip& clip = clips_[static_cast<size_t>(current_)].clip;
    elapsed_ += dt;

    long long now = step_at(clip, elapsed_);

    // A dt big enough to lap the whole animation fires each event once, not
    // once per lap. A three-second hitch over a half-second loop should leave
    // the game having taken one footstep, not six — and if events spawn
    // anything, six is a bug with consequences.
    const long long period = steps_per_period(clip);
    long long       from   = last_step_;
    if (clip.loop != Loop::Once && now - from > period) from = now - period;

    fire_events(from, now);
    last_step_ = now;

    // Keep the clock small. A looping animation left running for an hour would
    // otherwise push `elapsed_` somewhere float cannot resolve a frame
    // boundary, and the animation would start stuttering for no visible reason.
    if (clip.loop != Loop::Once) {
        const float length = clip_period(clip);
        if (length > 0.0f && elapsed_ >= length) {
            const float laps = std::floor(elapsed_ / length);
            elapsed_ -= laps * length;
            // The step counter is wound back by exactly as much, so the two
            // stay in step and no event is re-fired by the wrap itself.
            last_step_ -= static_cast<long long>(laps) * period;
        }
    }
}

int Animator2D::local_frame() const {
    if (current_ < 0) return 0;
    return clip_frame(clips_[static_cast<size_t>(current_)].clip, elapsed_);
}

int Animator2D::frame() const {
    if (current_ < 0) return 0;
    return clips_[static_cast<size_t>(current_)].clip.first_frame + local_frame();
}

bool Animator2D::finished() const {
    if (current_ < 0) return true;
    return clip_finished(clips_[static_cast<size_t>(current_)].clip, elapsed_);
}

std::string_view Animator2D::current_clip() const {
    if (current_ < 0) return {};
    return clips_[static_cast<size_t>(current_)].name;
}

}  // namespace d1::anim
