// d1/anim/tween.h
//
// What it does: moves a value from one thing to another over time, along an
// easing curve.
//
// Why it exists: this is the highest ratio of "how a game feels" to "lines of
// code" anywhere in the engine, and [math/easing.h](../math/easing.h) is only
// half of it. A curve reshapes a 0..1 progress; something still has to *own*
// the clock, know when it is finished, and decide what a second lap means.
// That is all this is.
//
// **A tween holds its value; it does not write to yours.** The obvious design
// is a `float*` the tween assigns to, and it dangles the first time a component
// is swap-removed out of a `ComponentStore` or a `std::vector` reallocates —
// which in this engine is routine rather than exotic. So the caller assigns:
//
//     Tween<Vec2> slide{ .from = { -300.0f, 40.0f }, .to = { 24.0f, 40.0f },
//                        .duration = 0.45f, .curve = Easing::OutBack };
//     // ... each frame:
//     slide.update(dt);
//     panel_position = slide.value();
//
// One visible line per frame at each call site, and nothing to outlive
// anything. It also means the whole class tests with no scene, no window and
// no allocation.
//
// **The fields are public and the state is one of them.** `elapsed` is where
// the tween is; assigning it seeks, and `restart()` is only a name for setting
// it to zero. That is deliberate — the same reasoning that makes `Sprite` and
// `ShapeStyle` plain structs with designated initializers rather than objects
// with twelve setters.
//
// **Not for rotations.** `Tween<Quat>` would compile and would be wrong:
// interpolating quaternions linearly does not give constant angular velocity
// and does not stay normalized. Tween the angle, or call
// [slerp()](../math/quat.h) yourself.
//
// How it connects: includes `math/` and nothing else, so it is usable by
// everything above `math` — a camera easing to a target, an audio fade, a UI
// panel. It is in `anim/` rather than `math/` because it owns a clock and
// `math/` is stateless; if `render2d/` ever needs one, that is the moment to
// move it down, since siblings may not include each other.

#pragma once

#include "d1/math/easing.h"
#include "d1/math/scalar.h"
#include "d1/math/vec.h"

#include <cmath>

namespace d1::anim {

// What happens when a tween reaches the end.
enum class Loop {
    // Stops there and reports done(). The common case, and the default.
    Once,
    // Starts over from the beginning. Never done().
    Repeat,
    // Runs back to the start, then forward again. Never done(). A lap is
    // therefore *two* durations, not one — a 1-second PingPong is 1 second out
    // and 1 second back.
    PingPong,
};

// ---------------------------------------------------------------------------
// The decisions, as plain functions over plain numbers. No template, no state,
// so the awkward parts — the delay, the wrap, the bounce, a duration of zero —
// are tested directly rather than through a Tween of something.

// Where a tween that has been alive for `elapsed` seconds has got to, as 0..1,
// **before** the easing curve. This one function is the only place Once,
// Repeat and PingPong differ.
//
// A duration of zero or less arrives immediately rather than dividing by zero:
// asking for an instant tween is a reasonable thing to do from data, and the
// answer to "how far through a zero-length thing are you" is "all the way".
inline float tween_progress(float elapsed, float duration, float delay, Loop loop) {
    // Checked *before* the clock, not after. The other order reads fine and is
    // wrong at exactly one instant: at elapsed == delay a zero-length tween
    // would report no progress while tween_done() below already reported
    // finished, so a value set from an instant tween would sit on `from`
    // forever. It still waits out its delay.
    if (duration <= 0.0f) return elapsed >= delay ? 1.0f : 0.0f;

    const float time = elapsed - delay;
    if (time <= 0.0f) return 0.0f;

    const float laps = time / duration;

    switch (loop) {
        case Loop::Once:
            return saturate(laps);
        case Loop::Repeat:
            // At exactly one lap this is 0 rather than 1, which is right: for
            // something that repeats, the end and the beginning are the same
            // place, and returning 1 would show the last frame twice.
            return laps - std::floor(laps);
        case Loop::PingPong: {
            // Two laps make a round trip. The second half is the first one
            // read backwards.
            const float pair = laps - 2.0f * std::floor(laps * 0.5f);
            return pair <= 1.0f ? pair : 2.0f - pair;
        }
    }
    return 0.0f;
}

// Whether a tween has finished. Only Once ever does; the other two are asking
// to run until something stops them.
inline bool tween_done(float elapsed, float duration, float delay, Loop loop) {
    if (loop != Loop::Once) return false;
    return elapsed - delay >= duration;
}

// ---------------------------------------------------------------------------

template <typename T>
struct Tween {
    // What it moves between. Both are copies, so nothing here can dangle.
    T from{};
    T to{};

    // Seconds. A duration of zero or less arrives immediately.
    float duration = 1.0f;

    // Seconds of nothing before it starts. Worth having built in: staggering a
    // row of menu items by 40 ms each is the difference between a list
    // appearing and a list arriving, and doing it by hand means every caller
    // keeps its own timer.
    float delay = 0.0f;

    // Almost everything a player sees wants an ease-out — things should arrive
    // gently — so that is the default rather than Linear.
    Easing curve = Easing::OutCubic;

    Loop loop = Loop::Once;

    // Where it has got to. Public because assigning it is how you seek, and
    // restart() is only a name for setting it to zero.
    float elapsed = 0.0f;

    // Negative time is clamped away rather than rejected: a tween run backwards
    // is a reasonable thing to ask for, and a negative `elapsed` would make
    // `delay` mean something different.
    void update(float dt) {
        elapsed += dt;
        if (elapsed < 0.0f) elapsed = 0.0f;
    }

    void restart() { elapsed = 0.0f; }

    // Straight to the end, and done. What a "skip" button does.
    void finish() { elapsed = delay + duration; }

    // 0..1 before the curve.
    float progress() const { return tween_progress(elapsed, duration, delay, loop); }

    // 0..1 after it. This is what the value is actually interpolated by, and
    // it can leave 0..1 in the middle when the curve is Back or Elastic.
    float eased() const { return ease(curve, progress()); }

    bool done() const { return tween_done(elapsed, duration, delay, loop); }

    // Found by lerp(), which is overloaded for float, double, Vec2, Vec3 and
    // Vec4 in math/. Anything else needs its own lerp in scope.
    T value() const { return lerp(from, to, eased()); }
};

}  // namespace d1::anim
