// d1/math/curve.h
//
// What it does: smooth paths through space. Bezier curves, which are steered
// by control points the curve does not pass through, and Catmull-Rom splines,
// which pass through every point they are given.
//
// Why both: they answer different questions. A Bezier is what you want when
// something is being shaped by hand — the control points are handles, and that
// is exactly how every vector drawing tool works. A Catmull-Rom is what you
// want when you already have the points and need a smooth path *through* them:
// a camera rail, a patrol route, a road following waypoints. Nobody wants to
// invent control handles for a list of waypoints they already placed.
//
// How it connects: includes vec.h. anim/Timeline and the camera controllers
// will use these; so will render3d/meshgen, for extruding and revolving a
// profile.
//
// These are templates on the point type, so the same call works for float,
// Vec2 and Vec3 — the formula is identical and writing it three times would
// mean three places for a sign to be wrong.

#pragma once

#include "d1/math/scalar.h"
#include "d1/math/vec.h"

#include <span>

namespace d1 {

// ------------------------------------------------------------------- Bezier
//
// The curve starts at the first point, ends at the last, and is *pulled*
// toward the ones in between without reaching them. The tangent at each end
// points straight at the neighbouring control point, which is what makes
// joining two Beziers smoothly a matter of keeping three points in a line.

template <typename T>
constexpr T bezier_quadratic(T p0, T p1, T p2, float t) {
    const float u = 1.0f - t;
    return p0 * (u * u) + p1 * (2.0f * u * t) + p2 * (t * t);
}

template <typename T>
constexpr T bezier_cubic(T p0, T p1, T p2, T p3, float t) {
    const float u = 1.0f - t;
    return p0 * (u * u * u) + p1 * (3.0f * u * u * t) + p2 * (3.0f * u * t * t) +
           p3 * (t * t * t);
}

// The direction of travel at t, *not* normalized — its length is the speed the
// parameter is moving at, which is itself useful. Normalize it to orient
// something along the path.
template <typename T>
constexpr T bezier_quadratic_tangent(T p0, T p1, T p2, float t) {
    return (p1 - p0) * (2.0f * (1.0f - t)) + (p2 - p1) * (2.0f * t);
}

template <typename T>
constexpr T bezier_cubic_tangent(T p0, T p1, T p2, T p3, float t) {
    const float u = 1.0f - t;
    return (p1 - p0) * (3.0f * u * u) + (p2 - p1) * (6.0f * u * t) + (p3 - p2) * (3.0f * t * t);
}

// --------------------------------------------------------------- Catmull-Rom
//
// Passes through p1 at t=0 and p2 at t=1. The outer two points are not on the
// curve at all — they only say which way it should be heading as it arrives
// and leaves, which is what makes consecutive segments join smoothly.

template <typename T>
constexpr T catmull_rom(T p0, T p1, T p2, T p3, float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
}

template <typename T>
constexpr T catmull_rom_tangent(T p0, T p1, T p2, T p3, float t) {
    const float t2 = t * t;
    return ((p2 - p0) + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * (2.0f * t) +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * (3.0f * t2)) * 0.5f;
}

// How many segments a list of points makes. Two points make one straight
// segment; fewer than two makes none.
constexpr size_t spline_segment_count(size_t point_count) {
    return point_count >= 2 ? point_count - 1 : 0;
}

// The point on segment `segment`, at `t` from 0 to 1 along it.
//
// The first and last segments have no outside neighbour to take their heading
// from, so the end point is reused. The effect is that the curve leaves the
// first point and arrives at the last one heading straight at its neighbour,
// which is the sensible default — the alternative, wrapping around, would make
// an open path behave like a closed loop.
template <typename T>
T spline_point(std::span<const T> points, size_t segment, float t) {
    if (points.empty()) return T{};
    if (points.size() == 1) return points[0];

    const size_t last = points.size() - 1;
    segment = segment < last ? segment : last - 1;

    const T p0 = points[segment > 0 ? segment - 1 : 0];
    const T p1 = points[segment];
    const T p2 = points[segment + 1];
    const T p3 = points[segment + 2 <= last ? segment + 2 : last];

    return catmull_rom(p0, p1, p2, p3, saturate(t));
}

template <typename T>
T spline_tangent(std::span<const T> points, size_t segment, float t) {
    if (points.size() < 2) return T{};

    const size_t last = points.size() - 1;
    segment = segment < last ? segment : last - 1;

    const T p0 = points[segment > 0 ? segment - 1 : 0];
    const T p1 = points[segment];
    const T p2 = points[segment + 1];
    const T p3 = points[segment + 2 <= last ? segment + 2 : last];

    return catmull_rom_tangent(p0, p1, p2, p3, saturate(t));
}

// The point at `t` from 0 to 1 across the *whole* path.
//
// Read the warning under arc length below before using this to move something:
// t here is "which fraction of the segments", not "which fraction of the
// distance", and the two are not the same.
template <typename T>
T spline_at(std::span<const T> points, float t) {
    const size_t segments = spline_segment_count(points.size());
    if (segments == 0) return points.empty() ? T{} : points[0];

    const float scaled = saturate(t) * float(segments);
    // floor, then pull back off the very end so t == 1 lands at the end of the
    // last segment rather than the start of one that does not exist.
    size_t segment = size_t(scaled);
    if (segment >= segments) segment = segments - 1;

    return spline_point(points, segment, scaled - float(segment));
}

template <typename T>
T spline_tangent_at(std::span<const T> points, float t) {
    const size_t segments = spline_segment_count(points.size());
    if (segments == 0) return T{};

    const float scaled = saturate(t) * float(segments);
    size_t segment = size_t(scaled);
    if (segment >= segments) segment = segments - 1;

    return spline_tangent(points, segment, scaled - float(segment));
}

// ----------------------------------------------------------------- arc length
//
// **The parameter is not distance.** This catches everyone once.
//
// Stepping t evenly does not move along the curve evenly: where the control
// points are far apart the curve covers more ground per unit of t, so anything
// driven directly by t speeds up and slows down for no reason the player can
// see. It is most obvious on a camera rail, where it reads as the camera
// lurching between waypoints.
//
// The fix is to measure the curve and then look up the t that corresponds to a
// given distance. These two functions are the measuring half. A full
// reparameterization table belongs with the systems that need it — anim and
// the camera controllers — and will be built there rather than guessed at here.

// Length by sampling. More samples, closer answer; the curve is always at
// least as long as the straight lines between samples, so this underestimates
// slightly and never overestimates.
template <typename T>
float bezier_cubic_length(T p0, T p1, T p2, T p3, int samples = 32) {
    if (samples < 1) return 0.0f;
    float total = 0.0f;
    T previous = p0;
    for (int i = 1; i <= samples; ++i) {
        const T current = bezier_cubic(p0, p1, p2, p3, float(i) / float(samples));
        total += length(current - previous);
        previous = current;
    }
    return total;
}

template <typename T>
float spline_length(std::span<const T> points, int samples_per_segment = 16) {
    const size_t segments = spline_segment_count(points.size());
    if (segments == 0 || samples_per_segment < 1) return 0.0f;

    float total = 0.0f;
    T previous = points[0];
    for (size_t segment = 0; segment < segments; ++segment) {
        for (int i = 1; i <= samples_per_segment; ++i) {
            const T current =
                spline_point(points, segment, float(i) / float(samples_per_segment));
            total += length(current - previous);
            previous = current;
        }
    }
    return total;
}

}  // namespace d1
