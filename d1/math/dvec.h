// d1/math/dvec.h
//
// What it does: DVec2, DVec3 and DMat4 — the same idea as Vec2/Vec3/Mat4, in
// double precision, for world positions in games whose world is large.
//
// Why they exist: a float has about 7 significant digits. At 10 km from the
// origin that is roughly a millimetre of resolution, which is fine. At 10,000
// km it is a metre, and objects visibly snap between positions as they move —
// the classic "far lands" wobble. A double has about 16 digits, which covers a
// solar system comfortably.
//
// Why they are not used everywhere: doubles are twice the memory, slower on
// the CPU, and useless on the GPU, which is float throughout. Paying that cost
// for a platformer would be silly. So the engine's rule (architecture rule 2)
// is that float is the default and these are opted into for one job: storing
// *where something is* in a big world.
//
// The pattern they exist to support is the floating origin. World positions are
// DVec3. Once per frame, everything near the camera is rebased — subtract the
// camera's world position, which cancels the huge numbers and leaves a small
// one — and from there on it is all float, all the way to the GPU:
//
//     const DVec3 camera_origin = camera.world_position;
//     const Vec3  relative      = to_local(ship.world_position, camera_origin);
//     draw(mat4_translation(relative));
//
// This is deliberately a *subset* of what vec.h offers. Cross products,
// reflection, slerp and the rest belong on the float side, after rebasing. If
// you find yourself wanting one of them here, the rebase probably wants to
// happen earlier.
//
// How it connects: includes vec.h and quat.h to convert into the float world.
// world/floating_origin is the module that will actually drive this.

#pragma once

#include "d1/math/mat.h"
#include "d1/math/quat.h"
#include "d1/math/vec.h"

#include <cstddef>
#include <format>

namespace d1 {

// --------------------------------------------------------------------- DVec2

struct DVec2 {
    double x = 0.0;
    double y = 0.0;

    constexpr double&       operator[](size_t i)       { return i == 0 ? x : y; }
    constexpr const double& operator[](size_t i) const { return i == 0 ? x : y; }

    friend bool operator==(DVec2, DVec2) = default;
};

constexpr DVec2 operator-(DVec2 v) { return { -v.x, -v.y }; }
constexpr DVec2 operator+(DVec2 a, DVec2 b) { return { a.x + b.x, a.y + b.y }; }
constexpr DVec2 operator-(DVec2 a, DVec2 b) { return { a.x - b.x, a.y - b.y }; }
constexpr DVec2 operator*(DVec2 v, double s) { return { v.x * s, v.y * s }; }
constexpr DVec2 operator*(double s, DVec2 v) { return v * s; }
constexpr DVec2 operator/(DVec2 v, double s) { return { v.x / s, v.y / s }; }
constexpr DVec2& operator+=(DVec2& a, DVec2 b) { a = a + b; return a; }
constexpr DVec2& operator-=(DVec2& a, DVec2 b) { a = a - b; return a; }

constexpr double dot(DVec2 a, DVec2 b) { return a.x * b.x + a.y * b.y; }
constexpr double length_squared(DVec2 v) { return dot(v, v); }
inline    double length(DVec2 v) { return std::sqrt(dot(v, v)); }
inline    double distance(DVec2 a, DVec2 b) { return length(b - a); }

inline DVec2 normalize(DVec2 v) {
    const double len = length(v);
    return len > epsilon_d ? v / len : DVec2{};
}

// --------------------------------------------------------------------- DVec3

struct DVec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    constexpr double&       operator[](size_t i)       { return i == 0 ? x : (i == 1 ? y : z); }
    constexpr const double& operator[](size_t i) const { return i == 0 ? x : (i == 1 ? y : z); }

    friend bool operator==(DVec3, DVec3) = default;
};

constexpr DVec3 operator-(DVec3 v) { return { -v.x, -v.y, -v.z }; }
constexpr DVec3 operator+(DVec3 a, DVec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
constexpr DVec3 operator-(DVec3 a, DVec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
constexpr DVec3 operator*(DVec3 v, double s) { return { v.x * s, v.y * s, v.z * s }; }
constexpr DVec3 operator*(double s, DVec3 v) { return v * s; }
constexpr DVec3 operator/(DVec3 v, double s) { return { v.x / s, v.y / s, v.z / s }; }
constexpr DVec3& operator+=(DVec3& a, DVec3 b) { a = a + b; return a; }
constexpr DVec3& operator-=(DVec3& a, DVec3 b) { a = a - b; return a; }

constexpr double dot(DVec3 a, DVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

constexpr DVec3 cross(DVec3 a, DVec3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

constexpr double length_squared(DVec3 v) { return dot(v, v); }
inline    double length(DVec3 v) { return std::sqrt(dot(v, v)); }
constexpr double distance_squared(DVec3 a, DVec3 b) { return length_squared(b - a); }
inline    double distance(DVec3 a, DVec3 b) { return length(b - a); }

inline DVec3 normalize(DVec3 v) {
    const double len = length(v);
    return len > epsilon_d ? v / len : DVec3{};
}

constexpr DVec3 lerp(DVec3 a, DVec3 b, double t) { return a + (b - a) * t; }

inline bool nearly_equal(DVec3 a, DVec3 b, double tolerance = epsilon_d) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) &&
           nearly_equal(a.z, b.z, tolerance);
}

// ----------------------------------------------------- crossing the boundary

// Widening is always safe — every float is exactly representable as a double.
constexpr DVec2 to_double(Vec2 v) { return { double(v.x), double(v.y) }; }
constexpr DVec3 to_double(Vec3 v) { return { double(v.x), double(v.y), double(v.z) }; }

// Narrowing is not. Use it on a value that is already small — a position that
// has been rebased, a velocity, a size. Narrowing a raw world position is the
// exact mistake these types exist to prevent.
constexpr Vec2 to_float(DVec2 v) { return { float(v.x), float(v.y) }; }
constexpr Vec3 to_float(DVec3 v) { return { float(v.x), float(v.y), float(v.z) }; }

// The floating-origin operation, and the reason this file exists.
//
// Subtracting happens in double, where both numbers still have all their
// digits, and only the small result is narrowed. Doing it the other way round —
// narrowing first, subtracting second — throws away the precision before the
// subtraction can use it, and is the bug this function exists to make hard.
constexpr Vec3 to_local(DVec3 world_position, DVec3 origin) {
    return to_float(world_position - origin);
}

constexpr DVec3 to_world(Vec3 local_position, DVec3 origin) {
    return origin + to_double(local_position);
}

// --------------------------------------------------------------------- DMat4
//
// A double-precision transform, for the same reason as DVec3: so that a model
// matrix for something 200,000 km away can be built without the translation
// losing its digits. Rotations stay float — a rotation is bounded by one turn,
// so float has plenty of precision for it, and the GPU takes floats anyway.
//
// Small on purpose. There is no double inverse, no double projection and no
// double frustum, because the answer to all of those is to rebase to float
// first and use mat.h.

struct DMat4 {
    // Columns, exactly like Mat4 — see the layout note at the top of mat.h.
    // The fourth column is the translation, which is the part that needs the
    // precision.
    DVec3 columns[3] = { { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } };
    DVec3 translation{ 0.0, 0.0, 0.0 };

    friend bool operator==(const DMat4&, const DMat4&) = default;
};

inline constexpr DMat4 dmat4_identity{};

constexpr DMat4 dmat4_translation(DVec3 t) {
    return DMat4{ { { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } }, t };
}

inline DMat4 dmat4_from_quat(Quat q) {
    const Quat n = normalize(q);
    return DMat4{ { to_double(rotate(n, axis::right)),
                    to_double(rotate(n, axis::up)),
                    to_double(rotate(n, axis::back)) },
                  { 0.0, 0.0, 0.0 } };
}

inline DMat4 dmat4_trs(DVec3 translation, Quat rotation, Vec3 scale) {
    const DMat4 r = dmat4_from_quat(rotation);
    return DMat4{ { r.columns[0] * double(scale.x),
                    r.columns[1] * double(scale.y),
                    r.columns[2] * double(scale.z) },
                  translation };
}

constexpr DVec3 transform_point(const DMat4& m, DVec3 p) {
    return m.columns[0] * p.x + m.columns[1] * p.y + m.columns[2] * p.z + m.translation;
}

constexpr DVec3 transform_direction(const DMat4& m, DVec3 d) {
    return m.columns[0] * d.x + m.columns[1] * d.y + m.columns[2] * d.z;
}

constexpr DMat4 operator*(const DMat4& a, const DMat4& b) {
    return DMat4{ { transform_direction(a, b.columns[0]),
                    transform_direction(a, b.columns[1]),
                    transform_direction(a, b.columns[2]) },
                  transform_point(a, b.translation) };
}

// The bridge to rendering: the same transform, rebased around `origin` and
// narrowed to a float Mat4 the GPU can use. Everything after this call is
// ordinary float maths.
inline Mat4 to_local_matrix(const DMat4& m, DVec3 origin) {
    return mat4_from_columns(vec4(to_float(m.columns[0]), 0.0f),
                             vec4(to_float(m.columns[1]), 0.0f),
                             vec4(to_float(m.columns[2]), 0.0f),
                             vec4(to_local(m.translation, origin), 1.0f));
}

}  // namespace d1

template <>
struct std::formatter<d1::DVec2> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::DVec2& v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "({}, {})", v.x, v.y);
    }
};

template <>
struct std::formatter<d1::DVec3> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::DVec3& v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "({}, {}, {})", v.x, v.y, v.z);
    }
};
