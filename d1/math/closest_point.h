// d1/math/closest_point.h
//
// What it does: given a point and a shape, finds the spot on that shape
// nearest to it.
//
// Why it deserves its own file: this one question answers a surprising number
// of others. "Do these two shapes overlap" is usually "is the closest point
// between them nearer than the sum of their radii". "Which way do I push this
// character out of the wall" is the direction to the closest point. "Is the
// enemy within earshot" is the distance to the closest point of its bounds.
// Getting these right once means the intersection tests next door are mostly
// two lines each.
//
// How it connects: includes shapes.h. intersect.h is built on this.
//
// Every function returns a point *on* the shape — its surface or interior
// boundary — so asking for the closest point to something already inside gives
// back the point itself, not the nearest surface. The one exception is noted
// on closest_point_on_sphere.

#pragma once

#include "d1/math/shapes.h"
#include "d1/math/vec.h"

namespace d1 {

// The nearest point on a line segment.
//
// The whole routine is: project the point onto the infinite line, then clamp
// to the segment's ends. That clamp is the only difference between a segment
// and a line, and forgetting it is why capsules sometimes appear to extend
// forever.
inline Vec3 closest_point_on_segment(Vec3 a, Vec3 b, Vec3 point) {
    const Vec3 ab = b - a;
    const float length_sq = length_squared(ab);
    if (length_sq <= epsilon) return a;  // the segment is a point
    return a + ab * saturate(dot(point - a, ab) / length_sq);
}

// Nearest point inside or on an axis-aligned box — one clamp per axis, which
// is as cheap as this question ever gets. A point already inside comes back
// unchanged.
constexpr Vec3 closest_point_on_aabb(const AABB& box, Vec3 point) {
    return clamp(point, box.min, box.max);
}

// The same for a rotated box: rotate the question into the box's own space,
// where it is an AABB, then rotate the answer back.
inline Vec3 closest_point_on_obb(const OBB& obb, Vec3 point) {
    const Vec3 local = to_obb_space(obb, point);
    return from_obb_space(obb, clamp(local, -obb.half_extents, obb.half_extents));
}

// Nearest point on a sphere's *surface*, which is the exception mentioned at
// the top: a point inside gets pushed out to the shell rather than returned
// unchanged. That is what collision response wants — the shortest way out.
// A point exactly at the centre has no nearest surface point, so one is picked.
inline Vec3 closest_point_on_sphere(const Sphere& sphere, Vec3 point) {
    const Vec3 offset = point - sphere.center;
    const float len = length(offset);
    if (len <= epsilon) return sphere.center + axis::up * sphere.radius;
    return sphere.center + offset * (sphere.radius / len);
}

inline Vec3 closest_point_on_plane(const Plane& plane, Vec3 point) {
    return project_onto(plane, point);
}

// Nearest point on a triangle, including its edges and corners.
//
// The idea is Ericson's: a triangle divides the space around it into seven
// regions — three near a corner, three near an edge, one in front of the face —
// and the answer is different in each. Working out which region the point is in
// costs a handful of dot products, and each region's answer is then trivial.
// The alternative, projecting onto the plane and then clamping, is wrong in the
// corner regions in a way that is hard to see and produces characters that
// stick to the edges of ramps.
inline Vec3 closest_point_on_triangle(const Triangle& tri, Vec3 point) {
    const Vec3 ab = tri.b - tri.a;
    const Vec3 ac = tri.c - tri.a;

    // Outside near corner A?
    const Vec3 ap = point - tri.a;
    const float d1 = dot(ab, ap);
    const float d2 = dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return tri.a;

    // Outside near corner B?
    const Vec3 bp = point - tri.b;
    const float d3 = dot(ab, bp);
    const float d4 = dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return tri.b;

    // Beside edge AB?
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return tri.a + ab * (d1 / (d1 - d3));

    // Outside near corner C?
    const Vec3 cp = point - tri.c;
    const float d5 = dot(ab, cp);
    const float d6 = dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return tri.c;

    // Beside edge AC?
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return tri.a + ac * (d2 / (d2 - d6));

    // Beside edge BC?
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        return tri.b + (tri.c - tri.b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    }

    // In front of the face: project onto it using the weights already computed.
    const float denominator = 1.0f / (va + vb + vc);
    return tri.a + ab * (vb * denominator) + ac * (vc * denominator);
}

// The nearest pair of points on two segments, one on each.
//
// This is the routine capsule-against-capsule is built from, and it is the
// fiddliest thing in this file, because two segments can be parallel — in
// which case there is a whole range of equally close pairs and any of them
// will do — and because the nearest pair is often at an end rather than in the
// middle, so a clamp on one segment moves the answer on the other.
inline void closest_points_on_segments(Vec3 a_start, Vec3 a_end, Vec3 b_start, Vec3 b_end,
                                       Vec3& out_on_a, Vec3& out_on_b) {
    const Vec3 da = a_end - a_start;
    const Vec3 db = b_end - b_start;
    const Vec3 r = a_start - b_start;

    const float a_len_sq = length_squared(da);
    const float b_len_sq = length_squared(db);
    const float f = dot(db, r);

    float s = 0.0f;  // how far along segment A
    float t = 0.0f;  // how far along segment B

    if (a_len_sq <= epsilon && b_len_sq <= epsilon) {
        out_on_a = a_start;  // both are points
        out_on_b = b_start;
        return;
    }

    if (a_len_sq <= epsilon) {
        t = saturate(f / b_len_sq);  // A is a point
    } else {
        const float c = dot(da, r);
        if (b_len_sq <= epsilon) {
            s = saturate(-c / a_len_sq);  // B is a point
        } else {
            const float b = dot(da, db);
            const float denominator = a_len_sq * b_len_sq - b * b;

            // Zero here means parallel: every pair along the overlap is equally
            // close, so start from one end of A and let the clamps below sort
            // out the rest.
            s = denominator > epsilon ? saturate((b * f - c * b_len_sq) / denominator) : 0.0f;

            // Having picked a point on A, the nearest point on B follows — but
            // it may land off the end, and if it does, clamping it moves the
            // best point on A too.
            t = (b * s + f) / b_len_sq;
            if (t < 0.0f) {
                t = 0.0f;
                s = saturate(-c / a_len_sq);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = saturate((b - c) / a_len_sq);
            }
        }
    }

    out_on_a = a_start + da * s;
    out_on_b = b_start + db * t;
}

// The nearest point on a capsule's inner segment. Most capsule tests want this
// rather than a point on the capsule's surface, because the distance to the
// segment minus the radius *is* the distance to the capsule.
inline Vec3 closest_point_on_capsule_axis(const Capsule& capsule, Vec3 point) {
    return closest_point_on_segment(capsule.a, capsule.b, point);
}

// How far a point is from a shape — 0 when it is inside or on it. These are
// the forms most callers actually want, and writing them out saves repeating
// the same two lines everywhere.
inline float distance_to(const AABB& box, Vec3 point) {
    return distance(closest_point_on_aabb(box, point), point);
}
inline float distance_squared_to(const AABB& box, Vec3 point) {
    return distance_squared(closest_point_on_aabb(box, point), point);
}
inline float distance_to(const OBB& obb, Vec3 point) {
    return distance(closest_point_on_obb(obb, point), point);
}
inline float distance_to(const Triangle& tri, Vec3 point) {
    return distance(closest_point_on_triangle(tri, point), point);
}
inline float distance_to(const Capsule& capsule, Vec3 point) {
    return max(distance(closest_point_on_capsule_axis(capsule, point), point) - capsule.radius,
               0.0f);
}
// Negative inside, which is genuinely useful: the magnitude is how deep in it
// is, and that is exactly the push-out distance a collision response needs.
inline float signed_distance_to(const Sphere& sphere, Vec3 point) {
    return distance(sphere.center, point) - sphere.radius;
}

}  // namespace d1
