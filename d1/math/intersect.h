// d1/math/intersect.h
//
// What it does: answers the two questions the engine asks about pairs of
// shapes. "Does this ray hit that, and where?" — raycast(). "Are these two
// touching at all?" — overlaps().
//
// Why the split: they cost very different amounts and are used in very
// different places. overlaps() returns a bool and is called on thousands of
// pairs per frame by culling and the broad phase, so it does the least work
// that can answer the question. raycast() returns where and which way the
// surface faced, which is what picking, line of sight and bullets all need,
// and is called on far fewer things.
//
// How it connects: includes closest_point.h, which most of the overlap tests
// are one line on top of. Nothing here knows about physics — these are the
// geometry primitives that physics/queries will later wrap with layer masks,
// distance limits and a broad phase.
//
// A note on distance limits: there are none here. A raycast reports the first
// hit at any distance, and a caller wanting a 10-metre limit checks
// hit.distance against it. Keeping the limit out of these keeps each one a
// single piece of geometry rather than geometry plus policy.

#pragma once

#include "d1/math/closest_point.h"
#include "d1/math/shapes.h"
#include "d1/math/vec.h"

namespace d1 {

// What a raycast found. `hit` is false and everything else is zero on a miss,
// so a caller that forgets to check gets a harmless result at the origin
// rather than stale values from a previous call.
struct RayHit {
    bool  hit      = false;
    float distance = 0.0f;  // world units along the ray, because direction is unit length
    Vec3  point{};
    Vec3  normal{};         // always faces back toward the ray

    // So `if (raycast(...))` reads naturally. Explicit, so a RayHit cannot
    // quietly turn into a number in arithmetic.
    explicit operator bool() const { return hit; }
};

// ---------------------------------------------------------------- ray tests

inline RayHit raycast(const Ray& ray, const Plane& plane) {
    const float facing = dot(plane.normal, ray.direction);

    // Parallel to the plane: either in it or never reaching it, and neither is
    // a hit worth reporting.
    if (nearly_zero(facing, 1e-8f)) return RayHit{};

    const float distance = (plane.distance - dot(plane.normal, ray.origin)) / facing;
    if (distance < 0.0f) return RayHit{};  // behind the ray

    return RayHit{ true, distance, ray_at(ray, distance),
                   facing < 0.0f ? plane.normal : -plane.normal };
}

inline RayHit raycast(const Ray& ray, const Sphere& sphere) {
    const Vec3 to_origin = ray.origin - sphere.center;
    const float along = dot(to_origin, ray.direction);
    const float outside = length_squared(to_origin) - sphere.radius * sphere.radius;

    // Starting outside and pointing away: no need to solve anything.
    if (outside > 0.0f && along > 0.0f) return RayHit{};

    const float discriminant = along * along - outside;
    if (discriminant < 0.0f) return RayHit{};  // the line misses entirely

    // The near root. Negative means the ray started inside, and the convention
    // there is a hit at distance 0 — the ray is already touching.
    const float distance = max(-along - std::sqrt(discriminant), 0.0f);
    const Vec3 point = ray_at(ray, distance);

    return RayHit{ true, distance, point, normalize(point - sphere.center) };
}

// The slab method: an AABB is three pairs of parallel planes, and the ray is
// inside the box only where it is between all three pairs at once. Track the
// latest entry and the earliest exit; if they cross over, the ray misses.
inline RayHit raycast(const Ray& ray, const AABB& box) {
    float enter = 0.0f;
    float exit = 3.4e38f;
    int   enter_axis = -1;
    float enter_sign = 0.0f;

    for (size_t axis = 0; axis < 3; ++axis) {
        const float direction = ray.direction[axis];
        const float origin = ray.origin[axis];

        if (nearly_zero(direction, 1e-8f)) {
            // Parallel to this pair of planes: it never crosses them, so it
            // either started between them or can never get between them.
            if (origin < box.min[axis] || origin > box.max[axis]) return RayHit{};
            continue;
        }

        const float inverse = 1.0f / direction;
        float near_hit = (box.min[axis] - origin) * inverse;
        float far_hit = (box.max[axis] - origin) * inverse;
        float sign = -1.0f;
        if (near_hit > far_hit) {
            const float swap = near_hit;
            near_hit = far_hit;
            far_hit = swap;
            sign = 1.0f;
        }

        if (near_hit > enter) {
            enter = near_hit;
            enter_axis = int(axis);
            enter_sign = sign;
        }
        exit = min(exit, far_hit);
        if (enter > exit) return RayHit{};
    }

    // enter_axis stays -1 when the ray started inside the box, because no slab
    // was ever entered. The hit is then at distance 0 facing back at the ray.
    Vec3 normal = -ray.direction;
    if (enter_axis >= 0) {
        normal = Vec3{};
        normal[size_t(enter_axis)] = enter_sign;
    }

    return RayHit{ true, enter, ray_at(ray, enter), normal };
}

// Moller-Trumbore. Works out where the hit falls inside the triangle before it
// works out how far away it is, so a ray missing the triangle costs two dot
// products and stops. Double-sided: a hit from behind counts, with the normal
// flipped to face the ray.
inline RayHit raycast(const Ray& ray, const Triangle& tri) {
    const Vec3 edge1 = tri.b - tri.a;
    const Vec3 edge2 = tri.c - tri.a;

    const Vec3 across = cross(ray.direction, edge2);
    const float determinant = dot(edge1, across);
    if (nearly_zero(determinant, 1e-10f)) return RayHit{};  // parallel to the triangle

    const float inverse = 1.0f / determinant;
    const Vec3 to_a = ray.origin - tri.a;

    const float u = dot(to_a, across) * inverse;
    if (u < 0.0f || u > 1.0f) return RayHit{};

    const Vec3 along = cross(to_a, edge1);
    const float v = dot(ray.direction, along) * inverse;
    if (v < 0.0f || u + v > 1.0f) return RayHit{};

    const float distance = dot(edge2, along) * inverse;
    if (distance < 0.0f) return RayHit{};

    const Vec3 face = normalize(cross(edge1, edge2));
    return RayHit{ true, distance, ray_at(ray, distance),
                   dot(face, ray.direction) < 0.0f ? face : -face };
}

// An OBB is an AABB that has been rotated, so the ray gets rotated the other
// way and the AABB test does the work. The hit comes back in the box's space
// and is rotated out again.
inline RayHit raycast(const Ray& ray, const OBB& obb) {
    const Quat rotation = normalize(obb.rotation);
    const Quat inverse_rotation = conjugate(rotation);

    const Ray local{ rotate(inverse_rotation, ray.origin - obb.center),
                     rotate(inverse_rotation, ray.direction) };
    const AABB box{ -obb.half_extents, obb.half_extents };

    RayHit hit = raycast(local, box);
    if (!hit.hit) return hit;

    hit.point = obb.center + rotate(rotation, hit.point);
    hit.normal = rotate(rotation, hit.normal);
    return hit;
}

// A capsule is a cylinder with two hemispherical caps, and a ray can hit any
// of the three. Rather than stitching the cases together with careful
// inequalities, this tests all three and keeps the nearest — which is slightly
// more arithmetic and very much easier to be sure of.
inline RayHit raycast(const Ray& ray, const Capsule& capsule) {
    const Vec3 axis_vector = capsule.b - capsule.a;
    const float axis_length_sq = length_squared(axis_vector);

    // A capsule with no length is a sphere.
    if (axis_length_sq <= epsilon) return raycast(ray, Sphere{ capsule.a, capsule.radius });

    const auto keep_nearer = [](const RayHit& best, const RayHit& candidate) {
        if (!candidate.hit) return best;
        if (!best.hit || candidate.distance < best.distance) return candidate;
        return best;
    };

    RayHit best{};

    // The curved side, from the quadratic for an infinite cylinder about the
    // capsule's axis. Everything is scaled by the axis length squared, which
    // keeps it free of divisions until the end.
    const Vec3 to_origin = ray.origin - capsule.a;
    const float axis_dot_direction = dot(axis_vector, ray.direction);
    const float axis_dot_origin = dot(axis_vector, to_origin);

    const float a = axis_length_sq - axis_dot_direction * axis_dot_direction;
    const float b = axis_length_sq * dot(to_origin, ray.direction) -
                    axis_dot_origin * axis_dot_direction;
    const float c = axis_length_sq * (length_squared(to_origin) -
                                      capsule.radius * capsule.radius) -
                    axis_dot_origin * axis_dot_origin;

    // a is zero when the ray runs parallel to the axis — then it can only ever
    // reach the caps, which are tested below regardless.
    if (!nearly_zero(a, 1e-10f)) {
        const float discriminant = b * b - a * c;
        if (discriminant >= 0.0f) {
            const float distance = (-b - std::sqrt(discriminant)) / a;
            // How far along the axis the hit lands, as a fraction of its length.
            const float along_axis = axis_dot_origin + distance * axis_dot_direction;
            if (distance >= 0.0f && along_axis >= 0.0f && along_axis <= axis_length_sq) {
                const Vec3 point = ray_at(ray, distance);
                const Vec3 on_axis = capsule.a + axis_vector * (along_axis / axis_length_sq);
                best = RayHit{ true, distance, point, normalize(point - on_axis) };
            }
        }
    }

    best = keep_nearer(best, raycast(ray, Sphere{ capsule.a, capsule.radius }));
    best = keep_nearer(best, raycast(ray, Sphere{ capsule.b, capsule.radius }));
    return best;
}

// ------------------------------------------------------------ overlap tests

// Six comparisons, no arithmetic. This is why the broad phase uses AABBs even
// though almost nothing in a game is actually box-shaped.
constexpr bool overlaps(const AABB& a, const AABB& b) {
    return a.min.x <= b.max.x && a.max.x >= b.min.x &&
           a.min.y <= b.max.y && a.max.y >= b.min.y &&
           a.min.z <= b.max.z && a.max.z >= b.min.z;
}

// Squared, so there is no square root anywhere in the cheapest test in the
// engine.
constexpr bool overlaps(const Sphere& a, const Sphere& b) {
    const float reach = a.radius + b.radius;
    return distance_squared(a.center, b.center) <= reach * reach;
}

inline bool overlaps(const AABB& box, const Sphere& sphere) {
    return distance_squared_to(box, sphere.center) <= sphere.radius * sphere.radius;
}
inline bool overlaps(const Sphere& sphere, const AABB& box) { return overlaps(box, sphere); }

inline bool overlaps(const OBB& obb, const Sphere& sphere) {
    return distance_squared(closest_point_on_obb(obb, sphere.center), sphere.center) <=
           sphere.radius * sphere.radius;
}
inline bool overlaps(const Sphere& sphere, const OBB& obb) { return overlaps(obb, sphere); }

// A capsule is everything within `radius` of its segment, so this is the
// point-to-segment distance with the two radii added.
inline bool overlaps(const Capsule& capsule, const Sphere& sphere) {
    const Vec3 nearest = closest_point_on_capsule_axis(capsule, sphere.center);
    const float reach = capsule.radius + sphere.radius;
    return distance_squared(nearest, sphere.center) <= reach * reach;
}
inline bool overlaps(const Sphere& sphere, const Capsule& capsule) {
    return overlaps(capsule, sphere);
}

// And two capsules are the distance between their two segments.
inline bool overlaps(const Capsule& a, const Capsule& b) {
    Vec3 on_a, on_b;
    closest_points_on_segments(a.a, a.b, b.a, b.b, on_a, on_b);
    const float reach = a.radius + b.radius;
    return distance_squared(on_a, on_b) <= reach * reach;
}

inline bool overlaps(const Triangle& tri, const Sphere& sphere) {
    return distance_squared(closest_point_on_triangle(tri, sphere.center), sphere.center) <=
           sphere.radius * sphere.radius;
}
inline bool overlaps(const Sphere& sphere, const Triangle& tri) { return overlaps(tri, sphere); }

// Which side of a plane a shape is on, or whether it straddles it.
// 0 means it crosses; +1 entirely in front; -1 entirely behind.
inline int side_of(const Plane& plane, const Sphere& sphere) {
    const float d = signed_distance(plane, sphere.center);
    if (d > sphere.radius) return 1;
    if (d < -sphere.radius) return -1;
    return 0;
}

inline int side_of(const Plane& plane, const AABB& box) {
    // The box's reach along the plane normal. Taking the absolute value of the
    // normal handles all eight corners at once: whichever way the normal
    // points, this is the distance from the centre to the furthest corner in
    // that direction.
    const Vec3 h = half_size(box);
    const float reach = std::fabs(plane.normal.x) * h.x + std::fabs(plane.normal.y) * h.y +
                        std::fabs(plane.normal.z) * h.z;
    const float d = signed_distance(plane, center(box));
    if (d > reach) return 1;
    if (d < -reach) return -1;
    return 0;
}

inline bool overlaps(const Plane& plane, const Sphere& sphere) {
    return side_of(plane, sphere) == 0;
}
inline bool overlaps(const Plane& plane, const AABB& box) { return side_of(plane, box) == 0; }

// ------------------------------------------------------------------ culling

// Visible if it is not entirely behind any one of the six planes.
//
// This can say yes to something that is actually outside — a box just past a
// corner of the frustum can sit in front of every plane individually while
// being outside the pyramid they form. That is the standard trade and it is
// the right one: the mistake costs one object drawn that did not need to be,
// and the exact test costs more than that saves. It never says no to something
// visible, which is the direction that would actually matter.
inline bool overlaps(const Frustum& frustum, const Sphere& sphere) {
    for (const Plane& plane : frustum.planes) {
        if (signed_distance(plane, sphere.center) < -sphere.radius) return false;
    }
    return true;
}

inline bool overlaps(const Frustum& frustum, const AABB& box) {
    for (const Plane& plane : frustum.planes) {
        if (side_of(plane, box) < 0) return false;
    }
    return true;
}

inline bool contains(const Frustum& frustum, Vec3 point) {
    for (const Plane& plane : frustum.planes) {
        if (signed_distance(plane, point) < 0.0f) return false;
    }
    return true;
}

}  // namespace d1
