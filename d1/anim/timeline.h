// d1/anim/timeline.h
//
// What it does: runs several things over one clock — one after another, at the
// same time, after a wait, or at a single moment.
//
// Why it exists: [Tween](tween.h) animates one value, and almost nothing a game
// wants is one value. A menu appearing is a panel sliding in, its title fading
// a beat later, three buttons staggered behind that, and a sound at the moment
// the panel lands. Each of those is a tween; the awkward part is the *word*
// "later", and that is all this owns.
//
// **A track is a span of time and a function**, not a tween. A `Tween<T>` is a
// template, so a container of them would have to be a container of one type;
// instead a track hands its eased 0..1 progress to whatever you give it, and
// what that does with it is your business:
//
//     Timeline intro;
//     intro.append(0.45f, Easing::OutBack, [&](float t) {
//         panel_x = lerp(-300.0f, 24.0f, t);
//     });
//     intro.at(0.45f, [&] { play_sound(thud); });
//     intro.append(0.25f, Easing::OutCubic, [&](float t) { title_alpha = t; });
//     // ... each frame:
//     intro.update(dt);
//
// `append` puts a track after everything queued so far, which is what makes a
// sequence read as a sequence; `add` places one at an absolute time, which is
// how two things run together.
//
// **Three rules about when a track is applied, and each of them is a decision:**
//
//   1. **Nothing before it starts.** A track that has not begun does not apply
//      its 0 — otherwise two sequential tracks on one value would fight, the
//      second clamping to its own start while the first is still moving.
//   2. **Exactly once at 1.** When a track ends it applies its final value and
//      then stops applying anything, so it cannot clobber whatever runs next.
//   3. **A skipped track still lands.** One enormous `dt` — a breakpoint, a
//      loading hitch — must not leave a value half-animated forever, so a track
//      jumped clean over is applied at 1 on the way past.
//
// **A callback fires once, and in time order.** Several inside one `dt` all
// fire, earliest first, which is why they are kept sorted rather than in the
// order they were added.
//
// How it connects: `math/` plus `<functional>` and `<vector>`. No rendering, no
// platform, so it tests with no window.

#pragma once

#include "d1/math/easing.h"

#include <cstddef>
#include <functional>
#include <vector>

namespace d1::anim {

// What a track does with its eased progress. Takes 0..1, which the curve may
// push outside that range in the middle when it is Back or Elastic.
using TrackApply = std::function<void(float)>;

// What a moment does. Takes nothing: it is a point, not a span.
using TrackFire = std::function<void()>;

class Timeline {
public:
    // One span of time and the function it drives. `duration` of zero or less
    // applies once at 1 and is finished — useful for a state change that wants
    // to sit in a sequence.
    void add(float start, float duration, Easing curve, TrackApply apply);

    // The same, starting where everything queued so far ends — which is what
    // makes a sequence read as one.
    void append(float duration, Easing curve, TrackApply apply);

    // Does nothing, for `seconds`. Only moves where the next `append` lands.
    void wait(float seconds);

    // One thing, at one moment.
    void at(float when, TrackFire fire);

    // The same, at the end of everything queued so far.
    void then(TrackFire fire);

    // Runs the clock forward. A negative dt is clamped away rather than
    // rewinding: undoing a fired callback is not a thing this can do, so
    // pretending to is worse than refusing.
    void update(float dt);

    // Back to the beginning, with every track and every callback re-armed.
    void restart();

    // Forgets everything. The clock goes back to zero with it.
    void clear();

    // Straight to the end. Every track lands on its final value and every
    // callback that had not fired does — which is what a "skip the cutscene"
    // button has to do, or half the state it was setting up never happens.
    void finish();

    float time() const { return time_; }

    // Where the last thing in it ends. This is what `append` appends after and
    // what `done()` is measured against.
    float duration() const { return duration_; }

    bool done() const;

    size_t track_count() const { return tracks_.size(); }
    size_t callback_count() const { return callbacks_.size(); }

private:
    struct Track {
        float      start    = 0.0f;
        float      duration = 0.0f;
        Easing     curve    = Easing::Linear;
        TrackApply apply;
        bool       finished = false;
    };

    struct Callback {
        float     when = 0.0f;
        TrackFire fire;
        bool      fired = false;
    };

    // Applies every track and fires every callback that `time_` has reached.
    // Shared by update() and finish(), which differ only in where the clock
    // ends up.
    void apply_up_to_now();

    std::vector<Track>    tracks_;
    std::vector<Callback> callbacks_;   // kept sorted by `when`
    float                 time_     = 0.0f;
    float                 duration_ = 0.0f;
};

}  // namespace d1::anim
