// d1/math/transform.h
//
// What it does: holds where something is, which way it is facing and how big
// it is — as three separate, readable pieces rather than sixteen floats.
//
// Why it exists when Mat4 already can: a matrix is what the GPU wants, but it
// is terrible to work with. "Move this two metres right" is one line on a
// Transform and a matrix multiply on a Mat4, and reading a position back out
// of a matrix means decomposing it. Gameplay code holds a Transform; the
// renderer asks for the matrix once per frame.
//
// How it connects: includes mat.h, so it can hand out the matrix. Entities,
// the scene hierarchy and the cameras all store one of these.
//
// The one limitation worth knowing: a Transform cannot represent shear, and
// combining a non-uniform scale with a rotation produces shear. Composing or
// inverting such a transform gives the nearest shear-free answer rather than
// the exact one — see the notes on the two functions where it matters. Uniform
// scale, which is the overwhelmingly common case, is always exact.

#pragma once

#include "d1/math/mat.h"
#include "d1/math/quat.h"
#include "d1/math/vec.h"

#include <format>

namespace d1 {

struct Transform {
    Vec3 position{ 0.0f, 0.0f, 0.0f };
    Quat rotation = quat_identity;
    Vec3 scale{ 1.0f, 1.0f, 1.0f };

    friend bool operator==(const Transform&, const Transform&) = default;
};

// Designated initializers make the common cases read plainly:
//     Transform t{ .position = {0, 2, 0} };
//     Transform t{ .rotation = quat_from_axis_y(radians(90)) };

inline constexpr Transform transform_identity{};

inline Mat4 to_matrix(const Transform& t) {
    return mat4_trs(t.position, t.rotation, t.scale);
}

inline Transform transform_from_matrix(const Mat4& m) {
    Transform t;
    decompose(m, t.position, t.rotation, t.scale);
    return t;
}

inline Vec3 transform_point(const Transform& t, Vec3 p) {
    return t.position + rotate(t.rotation, p * t.scale);
}

// A direction is unaffected by position, but scale still applies: a direction
// in a squashed object's local space really does come out squashed.
inline Vec3 transform_direction(const Transform& t, Vec3 d) {
    return rotate(t.rotation, d * t.scale);
}

// Ignores both position and scale — for normals and pure headings.
inline Vec3 transform_rotation_only(const Transform& t, Vec3 d) {
    return rotate(t.rotation, d);
}

inline Vec3 forward_of(const Transform& t) { return rotate(t.rotation, axis::forward); }
inline Vec3 right_of(const Transform& t)   { return rotate(t.rotation, axis::right); }
inline Vec3 up_of(const Transform& t)      { return rotate(t.rotation, axis::up); }

// Stacking a child onto its parent: `parent * child` gives the child's
// transform in whatever space the parent is expressed in. This is what the
// scene hierarchy walks down.
//
// Exact for uniform scale. With a non-uniform parent scale and a rotated
// child, the true result contains shear, which a Transform cannot hold; what
// comes back is the closest transform that can. Go through Mat4 if that
// matters.
inline Transform operator*(const Transform& parent, const Transform& child) {
    return Transform{ transform_point(parent, child.position),
                      parent.rotation * child.rotation,
                      parent.scale * child.scale };
}

// The transform that undoes this one. Exact for uniform scale; for a
// non-uniform one, scale and rotation do not commute and this is the nearest
// answer rather than the exact inverse.
inline Transform inverse(const Transform& t) {
    const Quat inverse_rotation = conjugate(normalize(t.rotation));
    const Vec3 inverse_scale{ nearly_zero(t.scale.x) ? 0.0f : 1.0f / t.scale.x,
                              nearly_zero(t.scale.y) ? 0.0f : 1.0f / t.scale.y,
                              nearly_zero(t.scale.z) ? 0.0f : 1.0f / t.scale.z };
    return Transform{ rotate(inverse_rotation, -t.position) * inverse_scale,
                      inverse_rotation, inverse_scale };
}

// Blends between two transforms — the basis of animation and of any camera
// that eases into position. Rotation uses slerp, so it takes the short way
// round rather than through some arbitrary intermediate orientation.
inline Transform lerp(const Transform& a, const Transform& b, float t) {
    return Transform{ lerp(a.position, b.position, t),
                      slerp(a.rotation, b.rotation, t),
                      lerp(a.scale, b.scale, t) };
}

// Turns to face a point, keeping upright.
inline void look_at(Transform& t, Vec3 target, Vec3 up = axis::up) {
    t.rotation = quat_look_rotation(target - t.position, up);
}

inline bool nearly_equal(const Transform& a, const Transform& b, float tolerance = epsilon) {
    return nearly_equal(a.position, b.position, tolerance) &&
           nearly_equal(a.scale, b.scale, tolerance) &&
           same_rotation(a.rotation, b.rotation, tolerance);
}

}  // namespace d1

template <>
struct std::formatter<d1::Transform> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Transform& t, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "pos {} rot {} scale {}", t.position, t.rotation,
                              t.scale);
    }
};
