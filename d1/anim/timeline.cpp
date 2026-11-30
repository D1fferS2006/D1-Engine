#include "d1/anim/timeline.h"

#include "d1/math/scalar.h"

#include <algorithm>
#include <utility>

namespace d1::anim {

void Timeline::add(float start, float duration, Easing curve, TrackApply apply) {
    if (!apply) return;

    const float begin = max(start, 0.0f);
    const float span  = max(duration, 0.0f);
    tracks_.push_back({ begin, span, curve, std::move(apply), false });
    duration_ = max(duration_, begin + span);
}

void Timeline::append(float duration, Easing curve, TrackApply apply) {
    add(duration_, duration, curve, std::move(apply));
}

void Timeline::wait(float seconds) {
    // Only moves where the next append lands, so there is nothing to store —
    // which is why this is not a track with an empty function.
    duration_ += max(seconds, 0.0f);
}

void Timeline::at(float when, TrackFire fire) {
    if (!fire) return;

    const float moment = max(when, 0.0f);

    // Kept sorted, because several callbacks inside one dt have to fire in
    // time order and a linear scan of an unsorted vector would fire them in
    // the order they happened to be added. upper_bound rather than lower_bound
    // so that two callbacks at the same moment keep the order they were given.
    const auto position = std::upper_bound(
        callbacks_.begin(), callbacks_.end(), moment,
        [](float value, const Callback& callback) { return value < callback.when; });
    callbacks_.insert(position, { moment, std::move(fire), false });

    duration_ = max(duration_, moment);
}

void Timeline::then(TrackFire fire) {
    at(duration_, std::move(fire));
}

void Timeline::update(float dt) {
    if (dt > 0.0f) time_ += dt;
    apply_up_to_now();
}

void Timeline::apply_up_to_now() {
    // Tracks in the order they were added, so that two of them driving one
    // value resolve the way the code reads.
    for (Track& track : tracks_) {
        if (track.finished) continue;
        if (time_ < track.start) continue;

        // A zero-length track is all the way through the moment it starts.
        const float raw = track.duration > 0.0f ? (time_ - track.start) / track.duration : 1.0f;
        const float progress = saturate(raw);

        track.apply(ease(track.curve, progress));

        // Marked here rather than at the top of the next frame, so a track
        // that a single enormous dt jumped clean over still applies its final
        // value exactly once on the way past.
        if (progress >= 1.0f) track.finished = true;
    }

    // Sorted by `when`, so this fires them earliest first.
    for (Callback& callback : callbacks_) {
        if (callback.fired) continue;
        if (time_ < callback.when) break;   // and everything after it is later still
        callback.fire();
        callback.fired = true;
    }
}

void Timeline::restart() {
    time_ = 0.0f;
    for (Track& track : tracks_) track.finished = false;
    for (Callback& callback : callbacks_) callback.fired = false;
}

void Timeline::clear() {
    tracks_.clear();
    callbacks_.clear();
    time_     = 0.0f;
    duration_ = 0.0f;
}

void Timeline::finish() {
    time_ = duration_;
    apply_up_to_now();
}

bool Timeline::done() const {
    if (time_ < duration_) return false;
    for (const Track& track : tracks_) {
        if (!track.finished) return false;
    }
    for (const Callback& callback : callbacks_) {
        if (!callback.fired) return false;
    }
    return true;
}

}  // namespace d1::anim
