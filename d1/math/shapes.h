// d1/math/shapes.h
//
// What it does: the eight geometric shapes the rest of the engine describes
// the world with — Ray, AABB, Sphere, Plane, OBB, Capsule, Triangle, Frustum —
// and the small queries that belong to each one on its own.
//
// Why they live in math/ rather than physics/: almost everything uses them,
// and most of it is not physics. Culling needs a Frustum and an AABB, picking
// needs a Ray, an audio source needs a Sphere, the scene's spatial index needs
// AABBs, and a shadow map needs to fit an AABB around a light's view. If these
// lived in physics/, a 2D game that never touches a rigidbody would still have
// to link the solver to ask whether two boxes overlap.
//
// How it connects: includes mat.h (so a Frustum can be pulled out of a
// view-projection matrix) and nothing else. The tests *between* shapes are
// next door in intersect.h; this file is only the shapes themselves.
//
// All of these are plain aggregates, so designated initializers work:
//
//     Sphere s{ .center = {0, 2, 0}, .radius = 1.5f };
//     AABB   box{ .min = {-1, -1, -1}, .max = {1, 1, 1} };

#pragma once

#include "d1/math/mat.h"
#include "d1/math/quat.h"
#include "d1/math/vec.h"

#include <array>
#include <format>

namespace d1 {

// ----------------------------------------------------------------------- Ray
//
// A starting point and a direction. Used for picking what the mouse is over,
// for line of sight, for bullets, and for every "what is in front of me"
// question in the engine.

struct Ray {
    Vec3 origin{ 0.0f, 0.0f, 0.0f };
    Vec3 direction{ 0.0f, 0.0f, -1.0f };  // must be normalized

    friend bool operator==(const Ray&, const Ray&) = default;
};

// The point `distance` along the ray. Because direction is unit length,
// `distance` is in world units — metres, not some parameter with no meaning.
// That is the whole reason the normalization is a requirement rather than a
// suggestion.
constexpr Vec3 ray_at(const Ray& ray, float distance) {
    return ray.origin + ray.direction * distance;
}

inline Ray ray_from_points(Vec3 from, Vec3 to) {
    return Ray{ from, normalize(to - from) };
}

// ---------------------------------------------------------------------- AABB
//
// An axis-aligned bounding box: two corners, and every face square to the
// world axes. The most useful shape in the engine despite being the least
// flexible, because overlap between two of them is six comparisons and no
// arithmetic at all. Broad-phase collision, frustum culling, spatial indexes
// and BVH nodes are all built out of these.

struct AABB {
    Vec3 min{ 0.0f, 0.0f, 0.0f };
    Vec3 max{ 0.0f, 0.0f, 0.0f };

    friend bool operator==(const AABB&, const AABB&) = default;
};

constexpr AABB aabb_from_center_size(Vec3 center, Vec3 size) {
    const Vec3 half = size * 0.5f;
    return AABB{ center - half, center + half };
}

constexpr AABB aabb_from_min_max(Vec3 a, Vec3 b) { return AABB{ min(a, b), max(a, b) }; }

// A box that contains nothing, built inside out so that the first expand()
// snaps it to that point. This is how you accumulate bounds over a list:
// start empty, expand for each item, and an empty list correctly gives a box
// that overlaps nothing rather than a box containing the origin.
inline AABB aabb_empty() {
    constexpr float big = 3.4e38f;
    return AABB{ splat3(big), splat3(-big) };
}

constexpr Vec3 center(const AABB& box)    { return (box.min + box.max) * 0.5f; }
constexpr Vec3 size(const AABB& box)      { return box.max - box.min; }
constexpr Vec3 half_size(const AABB& box) { return (box.max - box.min) * 0.5f; }

// False for a box built by aabb_empty() and never expanded.
constexpr bool is_valid(const AABB& box) {
    return box.min.x <= box.max.x && box.min.y <= box.max.y && box.min.z <= box.max.z;
}

constexpr float volume(const AABB& box) {
    const Vec3 s = size(box);
    return s.x * s.y * s.z;
}

// The surface area is what a BVH uses to decide where to split, so it is here
// rather than being rederived there.
constexpr float surface_area(const AABB& box) {
    const Vec3 s = size(box);
    return 2.0f * (s.x * s.y + s.y * s.z + s.z * s.x);
}

constexpr bool contains(const AABB& box, Vec3 point) {
    return point.x >= box.min.x && point.x <= box.max.x &&
           point.y >= box.min.y && point.y <= box.max.y &&
           point.z >= box.min.z && point.z <= box.max.z;
}

constexpr bool contains(const AABB& box, const AABB& inner) {
    return inner.min.x >= box.min.x && inner.max.x <= box.max.x &&
           inner.min.y >= box.min.y && inner.max.y <= box.max.y &&
           inner.min.z >= box.min.z && inner.max.z <= box.max.z;
}

constexpr AABB expand(const AABB& box, Vec3 point) {
    return AABB{ min(box.min, point), max(box.max, point) };
}

constexpr AABB merge(const AABB& a, const AABB& b) {
    return AABB{ min(a.min, b.min), max(a.max, b.max) };
}

// Pushes every face out by `amount`. Used to give collision a little slack, and
// to build the "fat" bounds a BVH uses so small movements need no rebuild.
constexpr AABB grow(const AABB& box, float amount) {
    return AABB{ box.min - splat3(amount), box.max + splat3(amount) };
}

inline std::array<Vec3, 8> corners(const AABB& box) {
    return { Vec3{ box.min.x, box.min.y, box.min.z }, Vec3{ box.max.x, box.min.y, box.min.z },
             Vec3{ box.max.x, box.max.y, box.min.z }, Vec3{ box.min.x, box.max.y, box.min.z },
             Vec3{ box.min.x, box.min.y, box.max.z }, Vec3{ box.max.x, box.min.y, box.max.z },
             Vec3{ box.max.x, box.max.y, box.max.z }, Vec3{ box.min.x, box.max.y, box.max.z } };
}

// The axis-aligned box around a transformed box.
//
// Note what this cannot do: a rotated box is not axis-aligned, so the result is
// the smallest AABB that still contains it, which is bigger than the original.
// Transform repeatedly and it grows every time. Keep the untransformed box and
// re-derive, or use an OBB, which rotates without growing.
//
// The extent along each world axis is the sum of the absolute contributions of
// the three local axes — eight corner transforms collapsed into nine multiplies.
inline AABB transform_aabb(const Mat4& m, const AABB& box) {
    const Vec3 c = transform_point(m, center(box));
    const Vec3 h = half_size(box);
    const Vec3 extent{
        std::fabs(m[0].x) * h.x + std::fabs(m[1].x) * h.y + std::fabs(m[2].x) * h.z,
        std::fabs(m[0].y) * h.x + std::fabs(m[1].y) * h.y + std::fabs(m[2].y) * h.z,
        std::fabs(m[0].z) * h.x + std::fabs(m[1].z) * h.y + std::fabs(m[2].z) * h.z };
    return AABB{ c - extent, c + extent };
}

// -------------------------------------------------------------------- Sphere
//
// The cheapest shape to test anything against, which is why nearly every
// culling and broad-phase scheme starts with one and only looks closer if it
// passes.

struct Sphere {
    Vec3  center{ 0.0f, 0.0f, 0.0f };
    float radius = 0.0f;

    friend bool operator==(const Sphere&, const Sphere&) = default;
};

constexpr bool contains(const Sphere& sphere, Vec3 point) {
    return distance_squared(sphere.center, point) <= sphere.radius * sphere.radius;
}

// The sphere around a box. Always encloses it, and is always looser than the
// box was — the corner of a cube is further from the middle than its faces.
inline Sphere sphere_from_aabb(const AABB& box) {
    return Sphere{ center(box), length(half_size(box)) };
}

constexpr AABB aabb_from_sphere(const Sphere& sphere) {
    return AABB{ sphere.center - splat3(sphere.radius), sphere.center + splat3(sphere.radius) };
}

// --------------------------------------------------------------------- Plane
//
// An infinite flat surface, stored as a unit normal and how far along that
// normal the plane sits from the origin. Frustum sides, ground planes, water
// surfaces, mirrors and every "which side of this is that on" question.
//
// signed_distance() is positive in front of the plane — the side the normal
// points to. That sign convention is what every other function here assumes.

struct Plane {
    Vec3  normal{ 0.0f, 1.0f, 0.0f };
    float distance = 0.0f;  // dot(normal, point_on_plane)

    friend bool operator==(const Plane&, const Plane&) = default;
};

constexpr float signed_distance(const Plane& plane, Vec3 point) {
    return dot(plane.normal, point) - plane.distance;
}

inline Plane plane_from_point_normal(Vec3 point, Vec3 normal) {
    const Vec3 n = normalize(normal);
    return Plane{ n, dot(n, point) };
}

// From three points, wound counter-clockwise when seen from the front.
inline Plane plane_from_points(Vec3 a, Vec3 b, Vec3 c) {
    return plane_from_point_normal(a, cross(b - a, c - a));
}

// A plane that everything is in front of. Returned where a real plane would be
// degenerate — the far plane of a frustum with no far plane, for instance —
// so that a culling loop can test all six sides without special cases.
inline constexpr Plane plane_everything_inside{ { 0.0f, 0.0f, 0.0f }, -1.0f };

constexpr bool is_degenerate(const Plane& plane) {
    return length_squared(plane.normal) < 0.5f;
}

// Rescales a plane whose normal is not unit length, which is what the four
// arithmetic combinations of a matrix's rows produce.
inline Plane normalize(const Plane& plane) {
    const float len = length(plane.normal);
    if (len <= epsilon) return plane_everything_inside;
    return Plane{ plane.normal / len, plane.distance / len };
}

inline Vec3 project_onto(const Plane& plane, Vec3 point) {
    return point - plane.normal * signed_distance(plane, point);
}

// ----------------------------------------------------------------------- OBB
//
// An oriented bounding box: a box that can be rotated. Half the extents along
// each of its own three axes, plus the rotation that places those axes in the
// world.
//
// The reason to prefer it over an AABB: rotating an AABB means re-fitting an
// axis-aligned box around the rotated one, which makes it bigger every time.
// An OBB rotates for free and stays exactly as tight as it was. The price is
// that testing two of them needs the separating-axis theorem rather than six
// comparisons, which is why the broad phase still uses AABBs.

struct OBB {
    Vec3 center{ 0.0f, 0.0f, 0.0f };
    Vec3 half_extents{ 0.5f, 0.5f, 0.5f };
    Quat rotation = quat_identity;

    friend bool operator==(const OBB&, const OBB&) = default;
};

constexpr OBB obb_from_aabb(const AABB& box) {
    return OBB{ center(box), half_size(box), quat_identity };
}

// A point in the box's own space, where the box is an AABB centred on the
// origin. Most OBB tests are an AABB test wearing this conversion.
inline Vec3 to_obb_space(const OBB& obb, Vec3 point) {
    return rotate(conjugate(normalize(obb.rotation)), point - obb.center);
}

inline Vec3 from_obb_space(const OBB& obb, Vec3 local) {
    return obb.center + rotate(normalize(obb.rotation), local);
}

inline bool contains(const OBB& obb, Vec3 point) {
    const Vec3 local = abs(to_obb_space(obb, point));
    return local.x <= obb.half_extents.x && local.y <= obb.half_extents.y &&
           local.z <= obb.half_extents.z;
}

inline std::array<Vec3, 8> corners(const OBB& obb) {
    const Vec3 h = obb.half_extents;
    std::array<Vec3, 8> result{};
    const std::array<Vec3, 8> signs{ Vec3{-1,-1,-1}, Vec3{ 1,-1,-1}, Vec3{ 1, 1,-1},
                                     Vec3{-1, 1,-1}, Vec3{-1,-1, 1}, Vec3{ 1,-1, 1},
                                     Vec3{ 1, 1, 1}, Vec3{-1, 1, 1} };
    for (size_t i = 0; i < 8; ++i) result[i] = from_obb_space(obb, signs[i] * h);
    return result;
}

// The three world-space axes the box is built on, in order.
inline std::array<Vec3, 3> axes_of(const OBB& obb) {
    const Quat r = normalize(obb.rotation);
    return { rotate(r, axis::right), rotate(r, axis::up), rotate(r, axis::back) };
}

inline AABB aabb_from_obb(const OBB& obb) {
    AABB result = aabb_empty();
    for (Vec3 corner : corners(obb)) result = expand(result, corner);
    return result;
}

// ------------------------------------------------------------------- Capsule
//
// A line segment with a radius — a cylinder with a hemisphere on each end.
//
// This is the shape almost every character in almost every game is, because it
// is the one that behaves well: it has no corners to catch on the edges of
// steps, it slides along walls without snagging, and testing against it is
// barely more work than a sphere. A box catches, a sphere rolls, a capsule
// walks.

struct Capsule {
    Vec3  a{ 0.0f, 0.0f, 0.0f };  // the two ends of the inner segment,
    Vec3  b{ 0.0f, 1.0f, 0.0f };  // not of the capsule itself
    float radius = 0.5f;

    friend bool operator==(const Capsule&, const Capsule&) = default;
};

// From the total height of the capsule including both caps, standing up the Y
// axis from `base`. This is how a character controller thinks about it — "1.8
// metres tall" — rather than in terms of the inner segment.
inline Capsule capsule_standing(Vec3 base, float total_height, float radius) {
    const float straight = max(total_height - 2.0f * radius, 0.0f);
    return Capsule{ base + Vec3{ 0.0f, radius, 0.0f },
                    base + Vec3{ 0.0f, radius + straight, 0.0f }, radius };
}

constexpr AABB aabb_from_capsule(const Capsule& capsule) {
    return AABB{ min(capsule.a, capsule.b) - splat3(capsule.radius),
                 max(capsule.a, capsule.b) + splat3(capsule.radius) };
}

// ------------------------------------------------------------------ Triangle
//
// What every piece of loaded geometry is made of, and therefore what a raycast
// against the world eventually comes down to.

struct Triangle {
    Vec3 a{ 0.0f, 0.0f, 0.0f };
    Vec3 b{ 1.0f, 0.0f, 0.0f };
    Vec3 c{ 0.0f, 1.0f, 0.0f };

    friend bool operator==(const Triangle&, const Triangle&) = default;
};

// Counter-clockwise winding seen from the front, which is what OpenGL treats
// as front-facing by default and what glTF files use.
inline Vec3 normal_of(const Triangle& t) { return normalize(cross(t.b - t.a, t.c - t.a)); }

inline float area(const Triangle& t) { return length(cross(t.b - t.a, t.c - t.a)) * 0.5f; }

constexpr Vec3 centroid(const Triangle& t) { return (t.a + t.b + t.c) * (1.0f / 3.0f); }

inline Plane plane_of(const Triangle& t) { return plane_from_points(t.a, t.b, t.c); }

constexpr AABB aabb_from_triangle(const Triangle& t) {
    return AABB{ min(min(t.a, t.b), t.c), max(max(t.a, t.b), t.c) };
}

// Where a point sits on the triangle, as the three weights that mix its
// corners back into that point. All three between 0 and 1 means the point is
// inside; they always sum to 1.
//
// This is how a raycast turns a hit into a texture coordinate, a vertex colour
// or an interpolated normal — take the same weights and mix those instead.
inline Vec3 barycentric(const Triangle& t, Vec3 point) {
    const Vec3 v0 = t.b - t.a;
    const Vec3 v1 = t.c - t.a;
    const Vec3 v2 = point - t.a;

    const float d00 = dot(v0, v0);
    const float d01 = dot(v0, v1);
    const float d11 = dot(v1, v1);
    const float d20 = dot(v2, v0);
    const float d21 = dot(v2, v1);

    const float denominator = d00 * d11 - d01 * d01;
    if (nearly_zero(denominator, 1e-12f)) return Vec3{ 1.0f, 0.0f, 0.0f };  // degenerate

    const float v = (d11 * d20 - d01 * d21) / denominator;
    const float w = (d00 * d21 - d01 * d20) / denominator;
    return Vec3{ 1.0f - v - w, v, w };
}

// ------------------------------------------------------------------- Frustum
//
// The six planes bounding what a camera can see, all pointing inward, so a
// point is visible when it is in front of all six.
//
// This is what makes a large scene affordable: testing a bounding box against
// six planes costs almost nothing, and everything that fails is never
// transformed, never submitted and never drawn.

namespace frustum {
inline constexpr int left       = 0;
inline constexpr int right      = 1;
inline constexpr int bottom     = 2;
inline constexpr int top        = 3;
inline constexpr int near_plane = 4;
inline constexpr int far_plane  = 5;
inline constexpr int count      = 6;
}  // namespace frustum

struct Frustum {
    Plane planes[frustum::count]{};

    friend bool operator==(const Frustum&, const Frustum&) = default;
};

// Pulls the six planes straight out of a view-projection matrix.
//
// The trick — Gribb and Hartmann's — is that clip space is just the box
// -w <= x,y <= w and 0 <= z <= w, and each of those six inequalities is
// already a plane equation once the matrix rows are added or subtracted. No
// camera parameters are needed, and it works for perspective and orthographic
// alike.
//
// Two things worth knowing about the depth planes. The engine's perspective()
// is reversed-Z, so the plane at index `near_plane` is the near one and the
// plane at `far_plane` is *degenerate* — that is what "the far plane is at
// infinity" means, and it is stored as a plane everything is in front of so a
// culling loop can still test all six without a special case. A conventional
// projection such as ortho() produces both depth planes properly, but with the
// two swapped in the array. That never changes a culling result, because all
// six get tested either way; it only matters if you go looking at one by name.
inline Frustum frustum_from_matrix(const Mat4& view_projection) {
    const Vec4 r0 = row(view_projection, 0);
    const Vec4 r1 = row(view_projection, 1);
    const Vec4 r2 = row(view_projection, 2);
    const Vec4 r3 = row(view_projection, 3);

    // Each Vec4 here is the equation ax + by + cz + d >= 0.
    const auto to_plane = [](Vec4 equation) {
        return normalize(Plane{ xyz(equation), -equation.w });
    };

    Frustum result;
    result.planes[frustum::left]       = to_plane(r3 + r0);   //  x >= -w
    result.planes[frustum::right]      = to_plane(r3 - r0);   //  x <=  w
    result.planes[frustum::bottom]     = to_plane(r3 + r1);   //  y >= -w
    result.planes[frustum::top]        = to_plane(r3 - r1);   //  y <=  w
    result.planes[frustum::near_plane] = to_plane(r3 - r2);   //  z <=  w
    result.planes[frustum::far_plane]  = to_plane(r2);        //  z >=  0
    return result;
}

}  // namespace d1

template <>
struct std::formatter<d1::AABB> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::AABB& b, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "AABB[{} .. {}]", b.min, b.max);
    }
};

template <>
struct std::formatter<d1::Sphere> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Sphere& s, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "Sphere[{} r {}]", s.center, s.radius);
    }
};

template <>
struct std::formatter<d1::Plane> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Plane& p, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "Plane[n {} d {}]", p.normal, p.distance);
    }
};

template <>
struct std::formatter<d1::Ray> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Ray& r, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "Ray[{} -> {}]", r.origin, r.direction);
    }
};
