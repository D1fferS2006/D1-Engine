// d1/math/scalar.h
//
// What it does: the small numeric helpers that everything else in the engine
// reaches for — clamping, wrapping, remapping, and moving one number toward
// another over time.
//
// Why it exists: every one of these is three lines, and every one of them is
// written wrongly at least once if it is rewritten at each call site. Damping
// in particular is almost always written in a way that ties the game's feel to
// the frame rate, which is a bug that only shows up on someone else's machine.
//
// How it connects: this is the bottom of math/, and math/ includes nothing
// from the rest of the engine. The vector types are built on these.
//
// Everything here is constexpr and takes float, with double overloads where a
// large-world game would need them. There is no runtime cost to any of it.

#pragma once

#include <cmath>

namespace d1 {

// Tau is the circle constant: a full turn in radians. Half of it is pi, which
// is why so much trigonometry has a stray 2 in it.
inline constexpr float pi      = 3.14159265358979323846f;
inline constexpr float tau     = 6.28318530717958647692f;
inline constexpr float half_pi = 1.57079632679489661923f;

// The gap below which two floats are treated as the same number. Not a
// universal truth — it is a reasonable default for values in the range a game
// works in. Comparing two numbers near 1e7 needs a bigger tolerance.
inline constexpr float epsilon = 1e-6f;

constexpr float radians(float degrees) { return degrees * (pi / 180.0f); }
constexpr float degrees(float radians) { return radians * (180.0f / pi); }

constexpr float min(float a, float b) { return a < b ? a : b; }
constexpr float max(float a, float b) { return a > b ? a : b; }

// Holds a value between lo and hi.
constexpr float clamp(float value, float lo, float hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

// Clamp to 0..1, which comes up often enough to deserve a name of its own.
constexpr float saturate(float value) { return clamp(value, 0.0f, 1.0f); }

// Straight-line blend: t = 0 gives a, t = 1 gives b.
//
// Written as a + (b - a) * t rather than a * (1 - t) + b * t because the first
// form is one fewer multiply, and because it is guaranteed to return exactly b
// when t is exactly 1. The second form can miss by a bit, and an animation that
// never quite arrives is a genuinely annoying bug to find.
constexpr float lerp(float a, float b, float t) { return a + (b - a) * t; }

// The reverse: what t would produce this value? Returns 0 when a == b rather
// than dividing by zero.
constexpr float inverse_lerp(float a, float b, float value) {
    const float range = b - a;
    if (range > -epsilon && range < epsilon) return 0.0f;
    return (value - a) / range;
}

// Moves a value from one range to another: remap(5, 0, 10, 100, 200) is 150.
constexpr float remap(float value, float from_lo, float from_hi,
                      float to_lo, float to_hi) {
    return lerp(to_lo, to_hi, inverse_lerp(from_lo, from_hi, value));
}

// A smooth 0..1 ramp between two edges — flat at both ends, steepest in the
// middle. The classic use is fading something in by distance without the
// abrupt start and stop that a plain lerp gives.
constexpr float smoothstep(float edge0, float edge1, float x) {
    const float t = saturate(inverse_lerp(edge0, edge1, x));
    return t * t * (3.0f - 2.0f * t);
}

// Wraps a value into [lo, hi) — 370 degrees becomes 10. Unlike fmod, this is
// correct for negative input: wrap(-10, 0, 360) is 350, not -10.
inline float wrap(float value, float lo, float hi) {
    const float range = hi - lo;
    if (range <= 0.0f) return lo;
    const float offset = std::fmod(value - lo, range);
    return offset < 0.0f ? offset + range + lo : offset + lo;
}

// The shortest signed distance from one angle to another, in radians, always
// in -pi..pi. Turning from 350 to 10 degrees is +20, not -340 — which is the
// difference between a character glancing right and spinning most of the way
// around.
inline float angle_difference(float from, float to) {
    return wrap(to - from + pi, 0.0f, tau) - pi;
}

// Steps toward a target by at most max_delta, and lands exactly on it rather
// than overshooting. Good for anything that should move at a constant speed.
inline float move_toward(float current, float target, float max_delta) {
    const float difference = target - current;
    if (std::fabs(difference) <= max_delta) return target;
    return current + (difference > 0.0f ? max_delta : -max_delta);
}

// Frame-rate-independent smoothing — the thing a naive `value += (target -
// value) * 0.1f` gets wrong.
//
// That naive line moves 10% of the way per *frame*, so it converges twice as
// fast at 120 fps as at 60. The camera lag a player feels then depends on their
// hardware. This version asks for a half-life instead: the time in seconds for
// the remaining distance to halve, which is a real, frame-rate-free quantity.
// Pass the same half_life at any frame rate and it feels identical.
inline float damp(float current, float target, float half_life, float dt) {
    if (half_life <= 0.0f) return target;
    // 2^(-dt/half_life) is the fraction of the gap still left after dt seconds.
    return target + (current - target) * std::exp2(-dt / half_life);
}

// True when two floats are close enough to call equal. Always use this rather
// than ==: 0.1f + 0.2f is not 0.3f in binary floating point, and never will be.
inline bool nearly_equal(float a, float b, float tolerance = epsilon) {
    return std::fabs(a - b) <= tolerance;
}

inline bool nearly_zero(float a, float tolerance = epsilon) {
    return std::fabs(a) <= tolerance;
}

// Returns -1, 0 or +1. Zero gives zero, which is usually what callers want.
constexpr float sign(float value) {
    return value > 0.0f ? 1.0f : (value < 0.0f ? -1.0f : 0.0f);
}

// Squaring shows up constantly in distance and physics code, and writing it out
// means evaluating the expression twice.
constexpr float square(float value) { return value * value; }

// --------------------------------------------------------------------------
// Double versions, for the large-world path. Only world/floating_origin and
// the D* types need these; the rest of the engine uses the float ones above.

inline constexpr double pi_d      = 3.14159265358979323846;
inline constexpr double tau_d     = 6.28318530717958647692;
inline constexpr double epsilon_d = 1e-12;

constexpr double min(double a, double b) { return a < b ? a : b; }
constexpr double max(double a, double b) { return a > b ? a : b; }

constexpr double clamp(double value, double lo, double hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}
constexpr double saturate(double value) { return clamp(value, 0.0, 1.0); }
constexpr double lerp(double a, double b, double t) { return a + (b - a) * t; }
constexpr double square(double value) { return value * value; }

inline bool nearly_equal(double a, double b, double tolerance = epsilon_d) {
    return std::fabs(a - b) <= tolerance;
}

}  // namespace d1
