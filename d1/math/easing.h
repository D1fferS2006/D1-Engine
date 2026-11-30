// d1/math/easing.h
//
// What it does: reshapes a 0..1 progress value into a 0..1 progress value that
// moves differently — starting slowly, arriving slowly, overshooting and
// settling, or bouncing.
//
// Why it matters more than it looks: a menu that slides in at a constant speed
// reads as cheap, and the same menu on an ease-out curve reads as considered,
// with no other change. This is the highest ratio of "how a game feels" to
// "lines of code" anywhere in the engine. None of it is difficult; the value is
// in having all of it in one place, named consistently, so picking a curve is a
// decision rather than a rewrite.
//
// How it connects: includes scalar.h and nothing else. anim/Tween will take an
// Easing value and call ease() on it, which is why the enum exists alongside
// the individual functions — a curve has to be storable as data, in a save
// file or a tool, not only callable as code.
//
// The three shapes of every family:
//
//     ease_in_*      slow at the start, fast at the end   (entering)
//     ease_out_*     fast at the start, slow at the end   (arriving)
//     ease_in_out_*  slow at both ends, fast in the middle (moving between)
//
// Almost everything a player sees wants ease_out: things should arrive gently.
//
// Every function takes t in 0..1 and is exact at both ends — f(0) is 0 and
// f(1) is 1 — except back and elastic, which deliberately leave that range in
// the middle to overshoot. Values outside 0..1 follow the formula rather than
// being clamped; ease() below saturates first, so the data-driven path is
// always safe.

#pragma once

#include "d1/math/scalar.h"

namespace d1 {

// ------------------------------------------------------------------- the curves

constexpr float ease_linear(float t) { return t; }

constexpr float ease_in_quad(float t)  { return t * t; }
constexpr float ease_out_quad(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }
constexpr float ease_in_out_quad(float t) {
    return t < 0.5f ? 2.0f * t * t : 1.0f - square(-2.0f * t + 2.0f) * 0.5f;
}

constexpr float ease_in_cubic(float t)  { return t * t * t; }
constexpr float ease_out_cubic(float t) { const float u = 1.0f - t; return 1.0f - u * u * u; }
constexpr float ease_in_out_cubic(float t) {
    if (t < 0.5f) return 4.0f * t * t * t;
    const float u = -2.0f * t + 2.0f;
    return 1.0f - u * u * u * 0.5f;
}

constexpr float ease_in_quart(float t)  { return t * t * t * t; }
constexpr float ease_out_quart(float t) {
    const float u = 1.0f - t;
    return 1.0f - u * u * u * u;
}
constexpr float ease_in_out_quart(float t) {
    if (t < 0.5f) return 8.0f * t * t * t * t;
    const float u = -2.0f * t + 2.0f;
    return 1.0f - u * u * u * u * 0.5f;
}

constexpr float ease_in_quint(float t)  { return t * t * t * t * t; }
constexpr float ease_out_quint(float t) {
    const float u = 1.0f - t;
    return 1.0f - u * u * u * u * u;
}
constexpr float ease_in_out_quint(float t) {
    if (t < 0.5f) return 16.0f * t * t * t * t * t;
    const float u = -2.0f * t + 2.0f;
    return 1.0f - u * u * u * u * u * 0.5f;
}

inline float ease_in_sine(float t)  { return 1.0f - std::cos(t * half_pi); }
inline float ease_out_sine(float t) { return std::sin(t * half_pi); }
inline float ease_in_out_sine(float t) { return -(std::cos(pi * t) - 1.0f) * 0.5f; }

// The sharpest of the standard family — very slow, then very fast. Good for
// something arriving from off screen; too aggressive for anything subtle.
inline float ease_in_expo(float t) {
    return t <= 0.0f ? 0.0f : std::exp2(10.0f * t - 10.0f);
}
inline float ease_out_expo(float t) {
    return t >= 1.0f ? 1.0f : 1.0f - std::exp2(-10.0f * t);
}
inline float ease_in_out_expo(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    if (t < 0.5f) return std::exp2(20.0f * t - 10.0f) * 0.5f;
    return (2.0f - std::exp2(-20.0f * t + 10.0f)) * 0.5f;
}

// Follows the edge of a circle, which gives a distinctly mechanical feel —
// the motion starts or stops abruptly rather than tapering.
inline float ease_in_circ(float t)  { return 1.0f - std::sqrt(max(1.0f - t * t, 0.0f)); }
inline float ease_out_circ(float t) { return std::sqrt(max(1.0f - square(t - 1.0f), 0.0f)); }
inline float ease_in_out_circ(float t) {
    if (t < 0.5f) return (1.0f - std::sqrt(max(1.0f - square(2.0f * t), 0.0f))) * 0.5f;
    return (std::sqrt(max(1.0f - square(-2.0f * t + 2.0f), 0.0f)) + 1.0f) * 0.5f;
}

// Overshoots and comes back — a small wind-up before moving, or a small
// overshoot on arrival. The single most effective curve for making a UI feel
// alive, and the easiest to overdo.
constexpr float ease_in_back(float t) {
    constexpr float overshoot = 1.70158f;
    return (overshoot + 1.0f) * t * t * t - overshoot * t * t;
}
constexpr float ease_out_back(float t) {
    constexpr float overshoot = 1.70158f;
    const float u = t - 1.0f;
    return 1.0f + (overshoot + 1.0f) * u * u * u + overshoot * u * u;
}
constexpr float ease_in_out_back(float t) {
    constexpr float overshoot = 1.70158f * 1.525f;
    if (t < 0.5f) {
        return square(2.0f * t) * ((overshoot + 1.0f) * 2.0f * t - overshoot) * 0.5f;
    }
    const float u = 2.0f * t - 2.0f;
    return (u * u * ((overshoot + 1.0f) * u + overshoot) + 2.0f) * 0.5f;
}

// A spring: overshoots, comes back past, and rings down. Expensive-looking and
// best used sparingly — one element, not a whole screen.
inline float ease_in_elastic(float t) {
    constexpr float period = tau / 3.0f;
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return -std::exp2(10.0f * t - 10.0f) * std::sin((t * 10.0f - 10.75f) * period);
}
inline float ease_out_elastic(float t) {
    constexpr float period = tau / 3.0f;
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return std::exp2(-10.0f * t) * std::sin((t * 10.0f - 0.75f) * period) + 1.0f;
}
inline float ease_in_out_elastic(float t) {
    constexpr float period = tau / 4.5f;
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    if (t < 0.5f) {
        return -(std::exp2(20.0f * t - 10.0f) * std::sin((20.0f * t - 11.125f) * period)) * 0.5f;
    }
    return std::exp2(-20.0f * t + 10.0f) * std::sin((20.0f * t - 11.125f) * period) * 0.5f + 1.0f;
}

// Four diminishing hops. The constants are the standard ones: each bounce is
// the same parabola scaled down and shifted along.
constexpr float ease_out_bounce(float t) {
    constexpr float n = 7.5625f;
    constexpr float d = 2.75f;
    if (t < 1.0f / d)   return n * t * t;
    if (t < 2.0f / d)   { const float u = t - 1.5f / d;   return n * u * u + 0.75f; }
    if (t < 2.5f / d)   { const float u = t - 2.25f / d;  return n * u * u + 0.9375f; }
    const float u = t - 2.625f / d;
    return n * u * u + 0.984375f;
}
constexpr float ease_in_bounce(float t) { return 1.0f - ease_out_bounce(1.0f - t); }
constexpr float ease_in_out_bounce(float t) {
    if (t < 0.5f) return (1.0f - ease_out_bounce(1.0f - 2.0f * t)) * 0.5f;
    return (1.0f + ease_out_bounce(2.0f * t - 1.0f)) * 0.5f;
}

// Perlin's fade curve: like smoothstep, but with the *second* derivative zero
// at both ends as well as the first. Noise uses it because smoothstep's kink
// in curvature shows up as faint grid lines along the lattice.
constexpr float smootherstep(float t) {
    const float u = saturate(t);
    return u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
}

// ------------------------------------------------------- choosing one as data
//
// A tween has to store *which* curve it uses — in a save file, in a tool, in a
// table of UI animations — and a function pointer cannot be written to disk.
// This is the enum that can.

enum class Easing {
    Linear,
    InQuad,    OutQuad,    InOutQuad,
    InCubic,   OutCubic,   InOutCubic,
    InQuart,   OutQuart,   InOutQuart,
    InQuint,   OutQuint,   InOutQuint,
    InSine,    OutSine,    InOutSine,
    InExpo,    OutExpo,    InOutExpo,
    InCirc,    OutCirc,    InOutCirc,
    InBack,    OutBack,    InOutBack,
    InElastic, OutElastic, InOutElastic,
    InBounce,  OutBounce,  InOutBounce,
    Smoothstep, Smootherstep,
    Count
};

// Saturates first, so a t that has drifted slightly past 1 — which a frame
// timer will do — cannot make elastic or back produce something wild.
inline float ease(Easing curve, float t) {
    const float u = saturate(t);
    switch (curve) {
        case Easing::Linear:       return ease_linear(u);
        case Easing::InQuad:       return ease_in_quad(u);
        case Easing::OutQuad:      return ease_out_quad(u);
        case Easing::InOutQuad:    return ease_in_out_quad(u);
        case Easing::InCubic:      return ease_in_cubic(u);
        case Easing::OutCubic:     return ease_out_cubic(u);
        case Easing::InOutCubic:   return ease_in_out_cubic(u);
        case Easing::InQuart:      return ease_in_quart(u);
        case Easing::OutQuart:     return ease_out_quart(u);
        case Easing::InOutQuart:   return ease_in_out_quart(u);
        case Easing::InQuint:      return ease_in_quint(u);
        case Easing::OutQuint:     return ease_out_quint(u);
        case Easing::InOutQuint:   return ease_in_out_quint(u);
        case Easing::InSine:       return ease_in_sine(u);
        case Easing::OutSine:      return ease_out_sine(u);
        case Easing::InOutSine:    return ease_in_out_sine(u);
        case Easing::InExpo:       return ease_in_expo(u);
        case Easing::OutExpo:      return ease_out_expo(u);
        case Easing::InOutExpo:    return ease_in_out_expo(u);
        case Easing::InCirc:       return ease_in_circ(u);
        case Easing::OutCirc:      return ease_out_circ(u);
        case Easing::InOutCirc:    return ease_in_out_circ(u);
        case Easing::InBack:       return ease_in_back(u);
        case Easing::OutBack:      return ease_out_back(u);
        case Easing::InOutBack:    return ease_in_out_back(u);
        case Easing::InElastic:    return ease_in_elastic(u);
        case Easing::OutElastic:   return ease_out_elastic(u);
        case Easing::InOutElastic: return ease_in_out_elastic(u);
        case Easing::InBounce:     return ease_in_bounce(u);
        case Easing::OutBounce:    return ease_out_bounce(u);
        case Easing::InOutBounce:  return ease_in_out_bounce(u);
        case Easing::Smoothstep:   return smoothstep(0.0f, 1.0f, u);
        case Easing::Smootherstep: return smootherstep(u);
        case Easing::Count:        break;
    }
    return u;
}

// For tools and debug UI that want to list them.
inline const char* name_of(Easing curve) {
    switch (curve) {
        case Easing::Linear:       return "linear";
        case Easing::InQuad:       return "in-quad";
        case Easing::OutQuad:      return "out-quad";
        case Easing::InOutQuad:    return "in-out-quad";
        case Easing::InCubic:      return "in-cubic";
        case Easing::OutCubic:     return "out-cubic";
        case Easing::InOutCubic:   return "in-out-cubic";
        case Easing::InQuart:      return "in-quart";
        case Easing::OutQuart:     return "out-quart";
        case Easing::InOutQuart:   return "in-out-quart";
        case Easing::InQuint:      return "in-quint";
        case Easing::OutQuint:     return "out-quint";
        case Easing::InOutQuint:   return "in-out-quint";
        case Easing::InSine:       return "in-sine";
        case Easing::OutSine:      return "out-sine";
        case Easing::InOutSine:    return "in-out-sine";
        case Easing::InExpo:       return "in-expo";
        case Easing::OutExpo:      return "out-expo";
        case Easing::InOutExpo:    return "in-out-expo";
        case Easing::InCirc:       return "in-circ";
        case Easing::OutCirc:      return "out-circ";
        case Easing::InOutCirc:    return "in-out-circ";
        case Easing::InBack:       return "in-back";
        case Easing::OutBack:      return "out-back";
        case Easing::InOutBack:    return "in-out-back";
        case Easing::InElastic:    return "in-elastic";
        case Easing::OutElastic:   return "out-elastic";
        case Easing::InOutElastic: return "in-out-elastic";
        case Easing::InBounce:     return "in-bounce";
        case Easing::OutBounce:    return "out-bounce";
        case Easing::InOutBounce:  return "in-out-bounce";
        case Easing::Smoothstep:   return "smoothstep";
        case Easing::Smootherstep: return "smootherstep";
        case Easing::Count:        break;
    }
    return "unknown";
}

}  // namespace d1
