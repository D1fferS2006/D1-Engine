// d1/math/vec.h
//
// What it does: Vec2, Vec3 and Vec4 — the types that carry every position,
// direction, velocity, normal, colour and texture coordinate in the engine.
//
// Why it exists as its own thing at all: `pos + vel * dt` has to read like
// that. Written as vec3_add(pos, vec3_scale(vel, dt)) the same line stops
// being arithmetic and starts being punctuation, and physics code becomes
// unreadable. This is the one place the style rules explicitly allow operator
// overloading, and this is what they allow it for.
//
// Why the operations are free functions — length(v), dot(a, b), normalize(v)
// rather than v.length(): it is what GLSL does, and half of this maths will be
// written twice, once here and once in a shader. Keeping the two spellings
// identical means a line can be moved between C++ and GLSL without being
// rewritten, and a bug in one is visible in the other.
//
// How it connects: includes only scalar.h, which includes only <cmath>. This
// is the bottom of the engine, and everything above it uses these types.
//
// The types are plain aggregates with public members, so all of these work:
//
//     Vec3 a{1.0f, 2.0f, 3.0f};
//     Vec3 b{.x = 1.0f, .y = 2.0f, .z = 3.0f};
//     Vec3 c{};                                 // zero
//
// Float, always. The double types for large-world positions are in dvec.h, and
// a game that does not need them never sees them.

#pragma once

#include "d1/math/scalar.h"

#include <cstddef>
#include <format>

namespace d1 {

// ---------------------------------------------------------------------- Vec2

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    // Indexing, for loops and for matrix code that works a component at a
    // time. Written as a chain rather than (&x)[i] because taking a pointer to
    // one member and walking off the end of it is undefined behaviour, even
    // though it happens to work everywhere. The branches vanish whenever the
    // index is a constant, which it usually is.
    constexpr float&       operator[](size_t i)       { return i == 0 ? x : y; }
    constexpr const float& operator[](size_t i) const { return i == 0 ? x : y; }

    // Exact, component-by-component equality. Almost never what you want for
    // maths that has been through a calculation — use nearly_equal below.
    friend bool operator==(Vec2, Vec2) = default;
};

constexpr Vec2 operator-(Vec2 v) { return { -v.x, -v.y }; }

constexpr Vec2 operator+(Vec2 a, Vec2 b) { return { a.x + b.x, a.y + b.y }; }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return { a.x - b.x, a.y - b.y }; }
constexpr Vec2 operator*(Vec2 a, Vec2 b) { return { a.x * b.x, a.y * b.y }; }
constexpr Vec2 operator/(Vec2 a, Vec2 b) { return { a.x / b.x, a.y / b.y }; }

constexpr Vec2 operator*(Vec2 v, float s) { return { v.x * s, v.y * s }; }
constexpr Vec2 operator*(float s, Vec2 v) { return { v.x * s, v.y * s }; }
constexpr Vec2 operator/(Vec2 v, float s) { return { v.x / s, v.y / s }; }

constexpr Vec2& operator+=(Vec2& a, Vec2 b) { a = a + b; return a; }
constexpr Vec2& operator-=(Vec2& a, Vec2 b) { a = a - b; return a; }
constexpr Vec2& operator*=(Vec2& a, Vec2 b) { a = a * b; return a; }
constexpr Vec2& operator*=(Vec2& v, float s) { v = v * s; return v; }
constexpr Vec2& operator/=(Vec2& v, float s) { v = v / s; return v; }

// ---------------------------------------------------------------------- Vec3

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr float&       operator[](size_t i)       { return i == 0 ? x : (i == 1 ? y : z); }
    constexpr const float& operator[](size_t i) const { return i == 0 ? x : (i == 1 ? y : z); }

    friend bool operator==(Vec3, Vec3) = default;
};

constexpr Vec3 operator-(Vec3 v) { return { -v.x, -v.y, -v.z }; }

constexpr Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
constexpr Vec3 operator*(Vec3 a, Vec3 b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
constexpr Vec3 operator/(Vec3 a, Vec3 b) { return { a.x / b.x, a.y / b.y, a.z / b.z }; }

constexpr Vec3 operator*(Vec3 v, float s) { return { v.x * s, v.y * s, v.z * s }; }
constexpr Vec3 operator*(float s, Vec3 v) { return { v.x * s, v.y * s, v.z * s }; }
constexpr Vec3 operator/(Vec3 v, float s) { return { v.x / s, v.y / s, v.z / s }; }

constexpr Vec3& operator+=(Vec3& a, Vec3 b) { a = a + b; return a; }
constexpr Vec3& operator-=(Vec3& a, Vec3 b) { a = a - b; return a; }
constexpr Vec3& operator*=(Vec3& a, Vec3 b) { a = a * b; return a; }
constexpr Vec3& operator*=(Vec3& v, float s) { v = v * s; return v; }
constexpr Vec3& operator/=(Vec3& v, float s) { v = v / s; return v; }

// ---------------------------------------------------------------------- Vec4

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    constexpr float& operator[](size_t i) {
        return i == 0 ? x : (i == 1 ? y : (i == 2 ? z : w));
    }
    constexpr const float& operator[](size_t i) const {
        return i == 0 ? x : (i == 1 ? y : (i == 2 ? z : w));
    }

    friend bool operator==(Vec4, Vec4) = default;
};

constexpr Vec4 operator-(Vec4 v) { return { -v.x, -v.y, -v.z, -v.w }; }

constexpr Vec4 operator+(Vec4 a, Vec4 b) { return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w }; }
constexpr Vec4 operator-(Vec4 a, Vec4 b) { return { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w }; }
constexpr Vec4 operator*(Vec4 a, Vec4 b) { return { a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w }; }
constexpr Vec4 operator/(Vec4 a, Vec4 b) { return { a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w }; }

constexpr Vec4 operator*(Vec4 v, float s) { return { v.x * s, v.y * s, v.z * s, v.w * s }; }
constexpr Vec4 operator*(float s, Vec4 v) { return { v.x * s, v.y * s, v.z * s, v.w * s }; }
constexpr Vec4 operator/(Vec4 v, float s) { return { v.x / s, v.y / s, v.z / s, v.w / s }; }

constexpr Vec4& operator+=(Vec4& a, Vec4 b) { a = a + b; return a; }
constexpr Vec4& operator-=(Vec4& a, Vec4 b) { a = a - b; return a; }
constexpr Vec4& operator*=(Vec4& a, Vec4 b) { a = a * b; return a; }
constexpr Vec4& operator*=(Vec4& v, float s) { v = v * s; return v; }
constexpr Vec4& operator/=(Vec4& v, float s) { v = v / s; return v; }

// ------------------------------------------------------ shrinking and growing
// Named the way GLSL names them, so the same line works in a shader.

constexpr Vec2 xy(Vec3 v)  { return { v.x, v.y }; }
constexpr Vec2 xy(Vec4 v)  { return { v.x, v.y }; }
constexpr Vec3 xyz(Vec4 v) { return { v.x, v.y, v.z }; }

constexpr Vec3 vec3(Vec2 v, float z)        { return { v.x, v.y, z }; }
constexpr Vec4 vec4(Vec3 v, float w)        { return { v.x, v.y, v.z, w }; }
constexpr Vec4 vec4(Vec2 v, float z, float w) { return { v.x, v.y, z, w }; }

// The same value in every component. splat(0.5f) is a shorter, clearer
// {0.5f, 0.5f, 0.5f} when the number is an expression.
constexpr Vec2 splat2(float s) { return { s, s }; }
constexpr Vec3 splat3(float s) { return { s, s, s }; }
constexpr Vec4 splat4(float s) { return { s, s, s, s }; }

// ------------------------------------------------------------ dot and length

constexpr float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr float dot(Vec4 a, Vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

// Length without the square root.
//
// Use this whenever the answer is only being compared — "is this enemy within
// 10 metres" is length_squared(d) < 100.0f, and a square root per enemy per
// frame is a cost paid for nothing. Comparing squared lengths gives the same
// ordering because squaring is monotonic for non-negative numbers.
constexpr float length_squared(Vec2 v) { return dot(v, v); }
constexpr float length_squared(Vec3 v) { return dot(v, v); }
constexpr float length_squared(Vec4 v) { return dot(v, v); }

inline float length(Vec2 v) { return std::sqrt(dot(v, v)); }
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline float length(Vec4 v) { return std::sqrt(dot(v, v)); }

constexpr float distance_squared(Vec2 a, Vec2 b) { return length_squared(b - a); }
constexpr float distance_squared(Vec3 a, Vec3 b) { return length_squared(b - a); }
constexpr float distance_squared(Vec4 a, Vec4 b) { return length_squared(b - a); }

inline float distance(Vec2 a, Vec2 b) { return length(b - a); }
inline float distance(Vec3 a, Vec3 b) { return length(b - a); }
inline float distance(Vec4 a, Vec4 b) { return length(b - a); }

// Same direction, length 1.
//
// A zero-length vector has no direction, so there is no right answer for it.
// This returns the zero vector rather than a NaN, because a zero propagates
// visibly (something sits at the origin) while a NaN propagates invisibly and
// poisons every number it touches for the rest of the frame.
inline Vec2 normalize(Vec2 v) {
    const float len = length(v);
    return len > epsilon ? v / len : Vec2{};
}
inline Vec3 normalize(Vec3 v) {
    const float len = length(v);
    return len > epsilon ? v / len : Vec3{};
}
inline Vec4 normalize(Vec4 v) {
    const float len = length(v);
    return len > epsilon ? v / len : Vec4{};
}

inline bool is_normalized(Vec2 v, float tolerance = 1e-4f) {
    return nearly_equal(length_squared(v), 1.0f, tolerance);
}
inline bool is_normalized(Vec3 v, float tolerance = 1e-4f) {
    return nearly_equal(length_squared(v), 1.0f, tolerance);
}

// ------------------------------------------------------------------- cross

// In 3D the cross product is a vector perpendicular to both inputs, with a
// length equal to the area of the parallelogram they span. It is how every
// surface normal, every "which way is right from here", and every torque in
// the engine gets computed.
constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return { a.y * b.z - a.z * b.y,
             a.z * b.x - a.x * b.z,
             a.x * b.y - a.y * b.x };
}

// In 2D there is no perpendicular *vector* to two vectors, so the 2D cross is
// the one number a 3D cross would put in z. Its sign says whether b is turned
// left or right from a, which is what winding order and 2D torque need.
constexpr float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }

// Turned 90 degrees counter-clockwise. The 2D workhorse: surface normals,
// sidestepping, and the axes a 2D SAT test needs.
constexpr Vec2 perpendicular(Vec2 v) { return { -v.y, v.x }; }

// ------------------------------------------------------- blending and angles

constexpr Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }
constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
constexpr Vec4 lerp(Vec4 a, Vec4 b, float t) { return a + (b - a) * t; }

// The angle between two directions, in radians, always 0..pi. The clamp is not
// optional: a dot product of two unit vectors can come out as 1.0000001 from
// rounding, and acos of that is NaN.
inline float angle_between(Vec2 a, Vec2 b) {
    return std::acos(clamp(dot(normalize(a), normalize(b)), -1.0f, 1.0f));
}
inline float angle_between(Vec3 a, Vec3 b) {
    return std::acos(clamp(dot(normalize(a), normalize(b)), -1.0f, 1.0f));
}

// Signed angle in 2D, -pi..pi. Positive means b is counter-clockwise from a.
inline float signed_angle(Vec2 a, Vec2 b) {
    return std::atan2(cross(a, b), dot(a, b));
}

// The part of v that points along `onto`.
inline Vec3 project(Vec3 v, Vec3 onto) {
    const float denominator = dot(onto, onto);
    return denominator > epsilon ? onto * (dot(v, onto) / denominator) : Vec3{};
}
inline Vec2 project(Vec2 v, Vec2 onto) {
    const float denominator = dot(onto, onto);
    return denominator > epsilon ? onto * (dot(v, onto) / denominator) : Vec2{};
}

// What is left of v after the part along `onto` is taken away. Used constantly
// in collision response: strip the component heading into the wall and what
// remains is the slide along it.
inline Vec3 reject(Vec3 v, Vec3 onto) { return v - project(v, onto); }
inline Vec2 reject(Vec2 v, Vec2 onto) { return v - project(v, onto); }

// A bounce. `normal` must be normalized. Same formula and sign convention as
// GLSL's reflect, so it can be copied into a shader unchanged.
constexpr Vec3 reflect(Vec3 incident, Vec3 normal) {
    return incident - normal * (2.0f * dot(incident, normal));
}
constexpr Vec2 reflect(Vec2 incident, Vec2 normal) {
    return incident - normal * (2.0f * dot(incident, normal));
}

// Bending through a surface — light entering water, for example. `eta` is the
// ratio of the two refractive indices. Returns the zero vector on total
// internal reflection, which is what GLSL does and is a real physical case:
// past a certain angle the ray does not get through at all.
inline Vec3 refract(Vec3 incident, Vec3 normal, float eta) {
    const float cosine = dot(normal, incident);
    const float k = 1.0f - eta * eta * (1.0f - cosine * cosine);
    if (k < 0.0f) return Vec3{};
    return incident * eta - normal * (eta * cosine + std::sqrt(k));
}

// ----------------------------------------------------------- componentwise

constexpr Vec2 min(Vec2 a, Vec2 b) { return { min(a.x, b.x), min(a.y, b.y) }; }
constexpr Vec3 min(Vec3 a, Vec3 b) { return { min(a.x, b.x), min(a.y, b.y), min(a.z, b.z) }; }
constexpr Vec2 max(Vec2 a, Vec2 b) { return { max(a.x, b.x), max(a.y, b.y) }; }
constexpr Vec3 max(Vec3 a, Vec3 b) { return { max(a.x, b.x), max(a.y, b.y), max(a.z, b.z) }; }

constexpr Vec2 clamp(Vec2 v, Vec2 lo, Vec2 hi) { return min(max(v, lo), hi); }
constexpr Vec3 clamp(Vec3 v, Vec3 lo, Vec3 hi) { return min(max(v, lo), hi); }

inline Vec2 abs(Vec2 v) { return { std::fabs(v.x), std::fabs(v.y) }; }
inline Vec3 abs(Vec3 v) { return { std::fabs(v.x), std::fabs(v.y), std::fabs(v.z) }; }

// The largest and smallest single component. Used by bounding-box code and by
// the "which axis is this mostly pointing along" question.
constexpr float max_component(Vec3 v) { return max(v.x, max(v.y, v.z)); }
constexpr float min_component(Vec3 v) { return min(v.x, min(v.y, v.z)); }
constexpr float max_component(Vec2 v) { return max(v.x, v.y); }
constexpr float min_component(Vec2 v) { return min(v.x, v.y); }

// Caps length without changing direction. The standard fix for a velocity that
// can otherwise grow without bound.
inline Vec2 clamp_length(Vec2 v, float max_length) {
    const float len_sq = length_squared(v);
    if (len_sq <= max_length * max_length || len_sq <= epsilon) return v;
    return v * (max_length / std::sqrt(len_sq));
}
inline Vec3 clamp_length(Vec3 v, float max_length) {
    const float len_sq = length_squared(v);
    if (len_sq <= max_length * max_length || len_sq <= epsilon) return v;
    return v * (max_length / std::sqrt(len_sq));
}

inline Vec2 move_toward(Vec2 current, Vec2 target, float max_delta) {
    const Vec2 difference = target - current;
    const float len = length(difference);
    if (len <= max_delta || len <= epsilon) return target;
    return current + difference * (max_delta / len);
}
inline Vec3 move_toward(Vec3 current, Vec3 target, float max_delta) {
    const Vec3 difference = target - current;
    const float len = length(difference);
    if (len <= max_delta || len <= epsilon) return target;
    return current + difference * (max_delta / len);
}

// Frame-rate-independent smoothing — see damp() in scalar.h for why half_life
// is the right thing to ask for rather than a per-frame fraction.
inline Vec2 damp(Vec2 current, Vec2 target, float half_life, float dt) {
    if (half_life <= 0.0f) return target;
    return target + (current - target) * std::exp2(-dt / half_life);
}
inline Vec3 damp(Vec3 current, Vec3 target, float half_life, float dt) {
    if (half_life <= 0.0f) return target;
    return target + (current - target) * std::exp2(-dt / half_life);
}

inline bool nearly_equal(Vec2 a, Vec2 b, float tolerance = epsilon) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance);
}
inline bool nearly_equal(Vec3 a, Vec3 b, float tolerance = epsilon) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) &&
           nearly_equal(a.z, b.z, tolerance);
}
inline bool nearly_equal(Vec4 a, Vec4 b, float tolerance = epsilon) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) &&
           nearly_equal(a.z, b.z, tolerance) && nearly_equal(a.w, b.w, tolerance);
}

// --------------------------------------------------------------- directions
//
// The engine's handedness, stated once so nothing has to guess: right-handed,
// Y up, and -Z forward. This is what OpenGL uses and what glTF assumes, so
// following it means no axis flip when a model is loaded.

namespace axis {
inline constexpr Vec3 right   { 1.0f,  0.0f,  0.0f };
inline constexpr Vec3 left    {-1.0f,  0.0f,  0.0f };
inline constexpr Vec3 up      { 0.0f,  1.0f,  0.0f };
inline constexpr Vec3 down    { 0.0f, -1.0f,  0.0f };
inline constexpr Vec3 forward { 0.0f,  0.0f, -1.0f };
inline constexpr Vec3 back    { 0.0f,  0.0f,  1.0f };
inline constexpr Vec3 zero    { 0.0f,  0.0f,  0.0f };
inline constexpr Vec3 one     { 1.0f,  1.0f,  1.0f };
}  // namespace axis

// The 2D set. +Y is up, as it is in 3D and in normalised device coordinates.
//
// Worth knowing: a *pixel* coordinate has y growing downward, which is what
// ortho_2d() sets up, because that is how screens, images and text layout all
// number their rows. These constants are world space, not pixel space, and the
// projection matrix is what reconciles the two.
namespace axis2 {
inline constexpr Vec2 right { 1.0f,  0.0f };
inline constexpr Vec2 left  {-1.0f,  0.0f };
inline constexpr Vec2 up    { 0.0f,  1.0f };
inline constexpr Vec2 down  { 0.0f, -1.0f };
inline constexpr Vec2 zero  { 0.0f,  0.0f };
inline constexpr Vec2 one   { 1.0f,  1.0f };
}  // namespace axis2

}  // namespace d1

// ---------------------------------------------------------------- printing
//
// Makes log_info("at {}", position) work, and lets the test runner's CHECK_EQ
// print both sides when a comparison fails. Without these, a failing vector
// test can only say that two things differ, not what they were.

template <>
struct std::formatter<d1::Vec2> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Vec2& v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "({}, {})", v.x, v.y);
    }
};

template <>
struct std::formatter<d1::Vec3> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Vec3& v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "({}, {}, {})", v.x, v.y, v.z);
    }
};

template <>
struct std::formatter<d1::Vec4> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Vec4& v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "({}, {}, {}, {})", v.x, v.y, v.z, v.w);
    }
};
