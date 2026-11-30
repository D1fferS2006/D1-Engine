// d1/math/mat.h
//
// What it does: Mat3 and Mat4 — the transforms. A matrix bundles a rotation, a
// scale and a translation into one object that can be applied to a point in a
// single multiply, and, crucially, that can be *combined* with another one
// before being applied. That is what lets a hand attached to an arm attached
// to a body be positioned by multiplying three matrices together.
//
// Why column-major: because that is what OpenGL and GLSL use. Storing them any
// other way means either transposing on every upload or passing GL_TRUE to
// glUniformMatrix4fv and hoping nobody forgets. Matching the GPU means the
// bytes go straight across, and the same maths reads identically in a shader.
//
//     m[c]      column c, as a Vec4
//     m[c][r]   the element in row r of column c
//     data(m)   16 floats in the order the GPU wants them
//
// Multiplication order: a * b means "apply b first, then a", the same reading
// order as quaternions. So a model-view-projection is projection * view *
// model, and it is built right to left.
//
// How it connects: includes vec.h and quat.h. All quaternion/matrix conversion
// lives here rather than in quat.h, so the dependency runs one way and there
// is no cycle.

#pragma once

#include "d1/math/quat.h"
#include "d1/math/vec.h"

#include <cstddef>
#include <format>

namespace d1 {

// ---------------------------------------------------------------------- Mat3
//
// Rotation and scale, with no translation. Two jobs: 2D transforms, and the
// "normal matrix" that a 3D shader needs to transform surface normals.

struct Mat3 {
    // Defaults to the identity, so `Mat3 m;` is a transform that does nothing.
    Vec3 columns[3] = { { 1.0f, 0.0f, 0.0f },
                        { 0.0f, 1.0f, 0.0f },
                        { 0.0f, 0.0f, 1.0f } };

    constexpr Vec3&       operator[](size_t c)       { return columns[c]; }
    constexpr const Vec3& operator[](size_t c) const { return columns[c]; }

    friend bool operator==(const Mat3&, const Mat3&) = default;
};

inline constexpr Mat3 mat3_identity{};

constexpr Mat3 mat3_from_columns(Vec3 c0, Vec3 c1, Vec3 c2) { return Mat3{ { c0, c1, c2 } }; }

// Takes the matrix the way it is written down on paper — row by row.
constexpr Mat3 mat3_from_rows(Vec3 r0, Vec3 r1, Vec3 r2) {
    return Mat3{ { { r0.x, r1.x, r2.x }, { r0.y, r1.y, r2.y }, { r0.z, r1.z, r2.z } } };
}

constexpr Vec3 row(const Mat3& m, size_t r) { return { m[0][r], m[1][r], m[2][r] }; }

constexpr Vec3 operator*(const Mat3& m, Vec3 v) {
    return m[0] * v.x + m[1] * v.y + m[2] * v.z;
}

constexpr Mat3 operator*(const Mat3& a, const Mat3& b) {
    return mat3_from_columns(a * b[0], a * b[1], a * b[2]);
}

constexpr Mat3 operator*(const Mat3& m, float s) {
    return mat3_from_columns(m[0] * s, m[1] * s, m[2] * s);
}

constexpr Mat3 transpose(const Mat3& m) {
    return mat3_from_columns(row(m, 0), row(m, 1), row(m, 2));
}

constexpr float determinant(const Mat3& m) {
    return m[0].x * (m[1].y * m[2].z - m[2].y * m[1].z) -
           m[1].x * (m[0].y * m[2].z - m[2].y * m[0].z) +
           m[2].x * (m[0].y * m[1].z - m[1].y * m[0].z);
}

// Returns the identity for a singular matrix — one that squashes space flat and
// therefore cannot be undone. Returning identity keeps the frame rendering with
// something visibly wrong rather than filling the scene with NaN.
inline Mat3 inverse(const Mat3& m) {
    const float det = determinant(m);
    if (nearly_zero(det, 1e-12f)) return mat3_identity;
    const float inv = 1.0f / det;

    return mat3_from_columns(
        { (m[1].y * m[2].z - m[2].y * m[1].z) * inv,
          (m[2].y * m[0].z - m[0].y * m[2].z) * inv,
          (m[0].y * m[1].z - m[1].y * m[0].z) * inv },
        { (m[2].x * m[1].z - m[1].x * m[2].z) * inv,
          (m[0].x * m[2].z - m[2].x * m[0].z) * inv,
          (m[1].x * m[0].z - m[0].x * m[1].z) * inv },
        { (m[1].x * m[2].y - m[2].x * m[1].y) * inv,
          (m[2].x * m[0].y - m[0].x * m[2].y) * inv,
          (m[0].x * m[1].y - m[1].x * m[0].y) * inv });
}

// ---------------------------------------------------------------------- Mat4

struct Mat4 {
    Vec4 columns[4] = { { 1.0f, 0.0f, 0.0f, 0.0f },
                        { 0.0f, 1.0f, 0.0f, 0.0f },
                        { 0.0f, 0.0f, 1.0f, 0.0f },
                        { 0.0f, 0.0f, 0.0f, 1.0f } };

    constexpr Vec4&       operator[](size_t c)       { return columns[c]; }
    constexpr const Vec4& operator[](size_t c) const { return columns[c]; }

    friend bool operator==(const Mat4&, const Mat4&) = default;
};

inline constexpr Mat4 mat4_identity{};

constexpr Mat4 mat4_from_columns(Vec4 c0, Vec4 c1, Vec4 c2, Vec4 c3) {
    return Mat4{ { c0, c1, c2, c3 } };
}

constexpr Mat4 mat4_from_rows(Vec4 r0, Vec4 r1, Vec4 r2, Vec4 r3) {
    return mat4_from_columns({ r0.x, r1.x, r2.x, r3.x }, { r0.y, r1.y, r2.y, r3.y },
                             { r0.z, r1.z, r2.z, r3.z }, { r0.w, r1.w, r2.w, r3.w });
}

constexpr Vec4 row(const Mat4& m, size_t r) { return { m[0][r], m[1][r], m[2][r], m[3][r] }; }

// The 16 floats, in the order glUniformMatrix4fv wants them with transpose set
// to GL_FALSE. Valid only while the matrix is alive.
inline const float* data(const Mat4& m) { return &m.columns[0].x; }
inline float*       data(Mat4& m)       { return &m.columns[0].x; }

// The same for Mat3 — 9 floats for glUniformMatrix3fv. This is the one a
// shader needs for the normal matrix.
inline const float* data(const Mat3& m) { return &m.columns[0].x; }
inline float*       data(Mat3& m)       { return &m.columns[0].x; }

static_assert(sizeof(Mat4) == 16 * sizeof(float),
              "Mat4 must be 16 tightly packed floats, or data() cannot be handed to OpenGL");
static_assert(sizeof(Mat3) == 9 * sizeof(float), "Mat3 must be 9 tightly packed floats");

constexpr Vec4 operator*(const Mat4& m, Vec4 v) {
    return m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3] * v.w;
}

constexpr Mat4 operator*(const Mat4& a, const Mat4& b) {
    return mat4_from_columns(a * b[0], a * b[1], a * b[2], a * b[3]);
}

// A position: carried along by the translation part (w = 1).
constexpr Vec3 transform_point(const Mat4& m, Vec3 p) {
    return xyz(m * vec4(p, 1.0f));
}

// A direction: *not* moved by the translation (w = 0). Using transform_point
// on a velocity or a normal is one of the most common bugs in 3D code — the
// direction picks up the object's position and points somewhere absurd.
constexpr Vec3 transform_direction(const Mat4& m, Vec3 d) {
    return xyz(m * vec4(d, 0.0f));
}

// For projection matrices, where w comes back as something other than 1 and
// the divide is what actually produces perspective.
inline Vec3 transform_perspective(const Mat4& m, Vec3 p) {
    const Vec4 clip = m * vec4(p, 1.0f);
    if (nearly_zero(clip.w, 1e-12f)) return xyz(clip);
    return xyz(clip) / clip.w;
}

constexpr Mat4 transpose(const Mat4& m) {
    return mat4_from_columns(row(m, 0), row(m, 1), row(m, 2), row(m, 3));
}

constexpr Mat3 mat3_from_mat4(const Mat4& m) {
    return mat3_from_columns(xyz(m[0]), xyz(m[1]), xyz(m[2]));
}

constexpr Mat4 mat4_from_mat3(const Mat3& m) {
    return mat4_from_columns(vec4(m[0], 0.0f), vec4(m[1], 0.0f), vec4(m[2], 0.0f),
                             { 0.0f, 0.0f, 0.0f, 1.0f });
}

// The 2x2 sub-determinants are shared between the determinant and every entry
// of the inverse, so both are computed from the same twelve values rather than
// expanding sixteen 3x3 determinants independently.
constexpr float determinant(const Mat4& m) {
    const float b00 = m[0].x * m[1].y - m[0].y * m[1].x;
    const float b01 = m[0].x * m[1].z - m[0].z * m[1].x;
    const float b02 = m[0].x * m[1].w - m[0].w * m[1].x;
    const float b03 = m[0].y * m[1].z - m[0].z * m[1].y;
    const float b04 = m[0].y * m[1].w - m[0].w * m[1].y;
    const float b05 = m[0].z * m[1].w - m[0].w * m[1].z;
    const float b06 = m[2].x * m[3].y - m[2].y * m[3].x;
    const float b07 = m[2].x * m[3].z - m[2].z * m[3].x;
    const float b08 = m[2].x * m[3].w - m[2].w * m[3].x;
    const float b09 = m[2].y * m[3].z - m[2].z * m[3].y;
    const float b10 = m[2].y * m[3].w - m[2].w * m[3].y;
    const float b11 = m[2].z * m[3].w - m[2].w * m[3].z;

    return b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
}

// Returns the identity when the matrix cannot be inverted — see the Mat3 note
// above for why that is better than letting NaN loose.
inline Mat4 inverse(const Mat4& m) {
    const float a00 = m[0].x, a01 = m[0].y, a02 = m[0].z, a03 = m[0].w;
    const float a10 = m[1].x, a11 = m[1].y, a12 = m[1].z, a13 = m[1].w;
    const float a20 = m[2].x, a21 = m[2].y, a22 = m[2].z, a23 = m[2].w;
    const float a30 = m[3].x, a31 = m[3].y, a32 = m[3].z, a33 = m[3].w;

    const float b00 = a00 * a11 - a01 * a10;
    const float b01 = a00 * a12 - a02 * a10;
    const float b02 = a00 * a13 - a03 * a10;
    const float b03 = a01 * a12 - a02 * a11;
    const float b04 = a01 * a13 - a03 * a11;
    const float b05 = a02 * a13 - a03 * a12;
    const float b06 = a20 * a31 - a21 * a30;
    const float b07 = a20 * a32 - a22 * a30;
    const float b08 = a20 * a33 - a23 * a30;
    const float b09 = a21 * a32 - a22 * a31;
    const float b10 = a21 * a33 - a23 * a31;
    const float b11 = a22 * a33 - a23 * a32;

    const float det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
    if (nearly_zero(det, 1e-20f)) return mat4_identity;
    const float d = 1.0f / det;

    return mat4_from_columns(
        { ( a11 * b11 - a12 * b10 + a13 * b09) * d,
          (-a01 * b11 + a02 * b10 - a03 * b09) * d,
          ( a31 * b05 - a32 * b04 + a33 * b03) * d,
          (-a21 * b05 + a22 * b04 - a23 * b03) * d },
        { (-a10 * b11 + a12 * b08 - a13 * b07) * d,
          ( a00 * b11 - a02 * b08 + a03 * b07) * d,
          (-a30 * b05 + a32 * b02 - a33 * b01) * d,
          ( a20 * b05 - a22 * b02 + a23 * b01) * d },
        { ( a10 * b10 - a11 * b08 + a13 * b06) * d,
          (-a00 * b10 + a01 * b08 - a03 * b06) * d,
          ( a30 * b04 - a31 * b02 + a33 * b00) * d,
          (-a20 * b04 + a21 * b02 - a23 * b00) * d },
        { (-a10 * b09 + a11 * b07 - a12 * b06) * d,
          ( a00 * b09 - a01 * b07 + a02 * b06) * d,
          (-a30 * b03 + a31 * b01 - a32 * b00) * d,
          ( a20 * b03 - a21 * b01 + a22 * b00) * d });
}

// Defined at the bottom of this file, next to the other matrix-to-rotation
// conversion. Declared here because decompose() below needs it.
inline Quat quat_from_mat3(const Mat3& m);

// ------------------------------------------------------------- building them

constexpr Mat4 mat4_translation(Vec3 t) {
    return mat4_from_columns({ 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f },
                             { 0.0f, 0.0f, 1.0f, 0.0f }, vec4(t, 1.0f));
}

constexpr Mat4 mat4_scale(Vec3 s) {
    return mat4_from_columns({ s.x, 0.0f, 0.0f, 0.0f }, { 0.0f, s.y, 0.0f, 0.0f },
                             { 0.0f, 0.0f, s.z, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f });
}

constexpr Mat4 mat4_scale(float s) { return mat4_scale(splat3(s)); }

inline Mat3 mat3_from_quat(Quat q) {
    // The columns are just the basis vectors put through the rotation, which is
    // both the shortest way to write it and the easiest to believe.
    const Quat n = normalize(q);
    return mat3_from_columns(rotate(n, axis::right), rotate(n, axis::up), rotate(n, axis::back));
}

inline Mat4 mat4_from_quat(Quat q) { return mat4_from_mat3(mat3_from_quat(q)); }

inline Mat4 mat4_rotation_x(float radians) { return mat4_from_quat(quat_from_axis_x(radians)); }
inline Mat4 mat4_rotation_y(float radians) { return mat4_from_quat(quat_from_axis_y(radians)); }
inline Mat4 mat4_rotation_z(float radians) { return mat4_from_quat(quat_from_axis_z(radians)); }

// Scale, then rotate, then translate — the order every engine uses, because it
// is the only one where scaling does not drag the object away from its own
// origin and rotation happens about that origin rather than the world's.
inline Mat4 mat4_trs(Vec3 translation, Quat rotation, Vec3 scale) {
    const Mat3 r = mat3_from_quat(rotation);
    return mat4_from_columns(vec4(r[0] * scale.x, 0.0f), vec4(r[1] * scale.y, 0.0f),
                             vec4(r[2] * scale.z, 0.0f), vec4(translation, 1.0f));
}

// Splits a transform back into the three pieces it was built from.
//
// Only meaningful for a matrix that really is a scale, then a rotation, then a
// translation. A matrix carrying a shear has no such decomposition, and what
// comes back is the nearest thing that does.
inline void decompose(const Mat4& m, Vec3& translation, Quat& rotation, Vec3& scale) {
    translation = xyz(m[3]);

    Vec3 c0 = xyz(m[0]);
    Vec3 c1 = xyz(m[1]);
    Vec3 c2 = xyz(m[2]);

    scale = { length(c0), length(c1), length(c2) };

    // A negative determinant means the transform mirrors space. No rotation can
    // do that, so the flip is recorded as a negative scale on one axis. X is
    // the conventional choice — any single axis gives the same transform back.
    if (determinant(mat3_from_columns(c0, c1, c2)) < 0.0f) scale.x = -scale.x;

    if (!nearly_zero(scale.x)) c0 = c0 / scale.x;
    if (!nearly_zero(scale.y)) c1 = c1 / scale.y;
    if (!nearly_zero(scale.z)) c2 = c2 / scale.z;

    rotation = quat_from_mat3(mat3_from_columns(c0, c1, c2));
}

// The matrix that transforms surface normals.
//
// Normals cannot use the model matrix: a non-uniform scale that squashes a
// sphere into a pancake tilts its normals the wrong way, and lighting goes
// visibly wrong. The inverse transpose is the matrix that fixes it. For a pure
// rotation it is the same matrix back, so the cost is only paid where it is
// actually needed.
inline Mat3 normal_matrix(const Mat4& model) {
    return transpose(inverse(mat3_from_mat4(model)));
}

// ------------------------------------------------------------- the camera

// The view matrix for a camera at `eye` looking at `target`.
inline Mat4 look_at(Vec3 eye, Vec3 target, Vec3 up = axis::up) {
    const Vec3 f = normalize(target - eye);          // forward, toward the target
    Vec3 s = cross(f, up);
    if (nearly_zero(length_squared(s), 1e-12f)) {
        // Looking straight along `up`, so there is no unique right vector.
        s = cross(f, axis::back);
        if (nearly_zero(length_squared(s), 1e-12f)) s = cross(f, axis::right);
    }
    s = normalize(s);                                // right
    const Vec3 u = cross(s, f);                      // true up, square to both

    // A view matrix is the inverse of the camera's own transform. For a rigid
    // transform that inverse is just the transposed rotation plus a translation
    // by the negated, rotated eye — no general inverse needed.
    return mat4_from_columns({ s.x, u.x, -f.x, 0.0f },
                             { s.y, u.y, -f.y, 0.0f },
                             { s.z, u.z, -f.z, 0.0f },
                             { -dot(s, eye), -dot(u, eye), dot(f, eye), 1.0f });
}

// Perspective projection, reversed-Z, with the far plane at infinity.
//
// "Reversed-Z" means the near plane maps to depth 1 and distance maps toward 0,
// which is backwards from the textbook version and much better. Floating-point
// numbers are dense near zero and sparse further out; ordinary depth spends
// that precision close to the camera where nothing needs it, and runs out in
// the distance where everything z-fights. Reversing it puts the precision
// where the geometry is, and the far plane can then sit at infinity for free.
//
// Three things must be set for this to work, and all three are silent failures:
//
//     glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);   // GL 4.5+
//     glDepthFunc(GL_GREATER);                        // not GL_LESS
//     glClearDepth(0.0);                              // not 1.0
//
// Miss the first and everything is squashed; miss the second or third and the
// scene renders inside out. There is no error message for any of them.
//
// `fov_y` is the vertical field of view in radians; 60 degrees is a common
// choice. `aspect` is width / height in pixels. `near` is the closest visible
// distance, and it is the only thing left that costs precision, so keep it as
// large as the game can stand — 0.1 rather than 0.001.
inline Mat4 perspective(float fov_y, float aspect, float near_plane) {
    const float f = 1.0f / std::tan(fov_y * 0.5f);
    return mat4_from_columns({ f / aspect, 0.0f, 0.0f,  0.0f },
                             { 0.0f,       f,    0.0f,  0.0f },
                             { 0.0f,       0.0f, 0.0f, -1.0f },
                             { 0.0f,       0.0f, near_plane, 0.0f });
}

// Orthographic projection — no perspective, so distance does not shrink things.
// This is what 2D rendering uses, and what a shadow map uses for a sun.
//
// Depth maps near to 0 and far to 1, matching glClipControl(GL_ZERO_TO_ONE).
// To get the reversed-Z convention the perspective matrix above uses, pass the
// near and far arguments the other way round.
inline Mat4 ortho(float left, float right, float bottom, float top,
                  float near_plane, float far_plane) {
    const float rl = right - left;
    const float tb = top - bottom;
    const float fn = far_plane - near_plane;

    return mat4_from_columns({ 2.0f / rl, 0.0f, 0.0f, 0.0f },
                             { 0.0f, 2.0f / tb, 0.0f, 0.0f },
                             { 0.0f, 0.0f, -1.0f / fn, 0.0f },
                             { -(right + left) / rl, -(top + bottom) / tb,
                               -near_plane / fn, 1.0f });
}

// The common 2D case: pixel coordinates with the origin at the top-left, which
// is how sprites, text and UI are all naturally described.
inline Mat4 ortho_2d(float width, float height) {
    return ortho(0.0f, width, height, 0.0f, -1.0f, 1.0f);
}

// --------------------------------------------------- matrix back to rotation

// Shepperd's method again — the same four-branch choice as quat_look_rotation,
// picking whichever formula divides by the largest number. The matrix must be
// a pure rotation: normalize the columns first if it carries scale.
inline Quat quat_from_mat3(const Mat3& m) {
    const float trace = m[0].x + m[1].y + m[2].z;

    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        return { (m[1].z - m[2].y) / s, (m[2].x - m[0].z) / s, (m[0].y - m[1].x) / s,
                 0.25f * s };
    }
    if (m[0].x > m[1].y && m[0].x > m[2].z) {
        const float s = std::sqrt(1.0f + m[0].x - m[1].y - m[2].z) * 2.0f;
        return { 0.25f * s, (m[1].x + m[0].y) / s, (m[2].x + m[0].z) / s,
                 (m[1].z - m[2].y) / s };
    }
    if (m[1].y > m[2].z) {
        const float s = std::sqrt(1.0f + m[1].y - m[0].x - m[2].z) * 2.0f;
        return { (m[1].x + m[0].y) / s, 0.25f * s, (m[2].y + m[1].z) / s,
                 (m[2].x - m[0].z) / s };
    }
    const float s = std::sqrt(1.0f + m[2].z - m[0].x - m[1].y) * 2.0f;
    return { (m[2].x + m[0].z) / s, (m[2].y + m[1].z) / s, 0.25f * s,
             (m[0].y - m[1].x) / s };
}

inline Quat quat_from_mat4(const Mat4& m) { return quat_from_mat3(mat3_from_mat4(m)); }

inline bool nearly_equal(const Mat4& a, const Mat4& b, float tolerance = epsilon) {
    return nearly_equal(a[0], b[0], tolerance) && nearly_equal(a[1], b[1], tolerance) &&
           nearly_equal(a[2], b[2], tolerance) && nearly_equal(a[3], b[3], tolerance);
}

inline bool nearly_equal(const Mat3& a, const Mat3& b, float tolerance = epsilon) {
    return nearly_equal(a[0], b[0], tolerance) && nearly_equal(a[1], b[1], tolerance) &&
           nearly_equal(a[2], b[2], tolerance);
}

}  // namespace d1

// Printed a row at a time, because that is how a matrix is read on paper, even
// though it is stored a column at a time.
template <>
struct std::formatter<d1::Mat4> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Mat4& m, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "[{} | {} | {} | {}]", d1::row(m, 0), d1::row(m, 1),
                              d1::row(m, 2), d1::row(m, 3));
    }
};

template <>
struct std::formatter<d1::Mat3> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Mat3& m, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "[{} | {} | {}]", d1::row(m, 0), d1::row(m, 1),
                              d1::row(m, 2));
    }
};
