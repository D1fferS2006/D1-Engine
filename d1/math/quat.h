// d1/math/quat.h
//
// What it does: represents a rotation — four numbers that say "turned this far
// about this axis."
//
// Why not just three angles: euler angles look friendlier and cause two real
// problems. They hit gimbal lock — point straight up and two of the three axes
// become the same axis, so a degree of freedom silently disappears — and they
// cannot be blended sensibly, because interpolating three angles takes a
// path through space that nobody asked for. Quaternions have neither problem.
// They compose by multiplication, they interpolate along the shortest arc, and
// they never lock. The cost is that the four numbers mean nothing to look at,
// which is why from_euler and to_euler exist at the edges.
//
// The layout is x, y, z, w with the scalar *last*, because that is what glTF
// and every GPU convention use. Getting this backwards is a classic hour lost
// to a model that rotates almost-but-not-quite right.
//
// How it connects: includes vec.h and nothing else. Conversion to and from
// matrices lives in mat.h, which includes this — that way the dependency runs
// one direction and there is no cycle.
//
// A unit quaternion is a rotation. An arbitrary one is not, so anything built
// by hand or accumulated over many multiplications should be normalized.

#pragma once

#include "d1/math/vec.h"

#include <format>

namespace d1 {

struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;  // the identity rotation, so a default Quat does nothing

    friend bool operator==(Quat, Quat) = default;
};

inline constexpr Quat quat_identity{ 0.0f, 0.0f, 0.0f, 1.0f };

// ------------------------------------------------------------- arithmetic

constexpr Quat operator-(Quat q) { return { -q.x, -q.y, -q.z, -q.w }; }

constexpr Quat operator+(Quat a, Quat b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w };
}
constexpr Quat operator-(Quat a, Quat b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w };
}
constexpr Quat operator*(Quat q, float s) { return { q.x * s, q.y * s, q.z * s, q.w * s }; }
constexpr Quat operator*(float s, Quat q) { return q * s; }

// Composing two rotations. a * b means "do b, then a" — the same reading order
// as matrix multiplication, and the opposite of what most people guess first.
constexpr Quat operator*(Quat a, Quat b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
             a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
             a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

constexpr Quat& operator*=(Quat& a, Quat b) { a = a * b; return a; }

constexpr float dot(Quat a, Quat b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

constexpr float length_squared(Quat q) { return dot(q, q); }
inline    float length(Quat q)         { return std::sqrt(dot(q, q)); }

inline Quat normalize(Quat q) {
    const float len = length(q);
    return len > epsilon ? q * (1.0f / len) : quat_identity;
}

// The opposite rotation. For a unit quaternion this is also the inverse, and
// it is four sign flips rather than a division, so it is what rotation code
// should use.
constexpr Quat conjugate(Quat q) { return { -q.x, -q.y, -q.z, q.w }; }

// The opposite rotation, for a quaternion that may have drifted off unit
// length — which accumulating many multiplications will eventually do.
//
// This normalizes first, so what comes back is always a rotation. That is a
// deliberate departure from the textbook quaternion inverse, which for a
// quaternion of length L has length 1/L. The textbook version satisfies
// q * inverse(q) == 1 for any q, but feeding it to rotate() scales the vector
// by 1/L^2 — a silent shrinking bug that is very hard to see. Since a Quat in
// this engine always means a rotation, the useful answer is the one that is
// still a rotation. For a unit quaternion, which is the normal case, the two
// definitions agree exactly.
inline Quat inverse(Quat q) {
    return conjugate(normalize(q));
}

inline bool nearly_equal(Quat a, Quat b, float tolerance = epsilon) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) &&
           nearly_equal(a.z, b.z, tolerance) && nearly_equal(a.w, b.w, tolerance);
}

// q and -q are the *same* rotation — the four numbers differ but every vector
// lands in the same place. Comparing quaternions for "is this the same turn"
// has to allow for that, and a plain component comparison does not.
inline bool same_rotation(Quat a, Quat b, float tolerance = 1e-4f) {
    return nearly_equal(std::fabs(dot(normalize(a), normalize(b))), 1.0f, tolerance);
}

// ------------------------------------------------------------- construction

// `axis` must be normalized. The rotation is counter-clockwise when looking
// down the axis toward the origin — the right-hand rule.
inline Quat quat_from_axis_angle(Vec3 axis, float radians) {
    const float half = radians * 0.5f;
    const float s = std::sin(half);
    return { axis.x * s, axis.y * s, axis.z * s, std::cos(half) };
}

inline Quat quat_from_axis_x(float radians) { return quat_from_axis_angle(axis::right, radians); }
inline Quat quat_from_axis_y(float radians) { return quat_from_axis_angle(axis::up, radians); }
inline Quat quat_from_axis_z(float radians) { return quat_from_axis_angle(axis::back, radians); }

// Euler angles, in radians, as Vec3{pitch, yaw, roll} — x is pitch (nodding),
// y is yaw (turning), z is roll (tilting).
//
// They are applied yaw, then pitch, then roll, which is the order that behaves
// like a head or a camera: turning left and then looking up does what you
// expect, where the other orders do not. Every euler convention is a choice;
// this is the engine's, and to_euler undoes exactly this one.
inline Quat quat_from_euler(Vec3 pitch_yaw_roll) {
    return quat_from_axis_y(pitch_yaw_roll.y) *
           quat_from_axis_x(pitch_yaw_roll.x) *
           quat_from_axis_z(pitch_yaw_roll.z);
}

inline Quat quat_from_euler(float pitch, float yaw, float roll) {
    return quat_from_euler(Vec3{ pitch, yaw, roll });
}

// The shortest rotation that turns `from` into `to`. Both must be normalized.
inline Quat quat_from_to(Vec3 from, Vec3 to) {
    const float d = dot(from, to);

    // Facing the same way already.
    if (d > 1.0f - 1e-6f) return quat_identity;

    // Exactly opposite. There is no shortest arc — every half-turn about an
    // axis perpendicular to `from` is equally valid — so pick a perpendicular
    // axis. The cross with whichever world axis `from` is *least* aligned to
    // is the numerically safest one.
    if (d < -1.0f + 1e-6f) {
        Vec3 axis = cross(axis::right, from);
        if (length_squared(axis) < 1e-6f) axis = cross(axis::up, from);
        return quat_from_axis_angle(normalize(axis), pi);
    }

    const Vec3 c = cross(from, to);
    return normalize(Quat{ c.x, c.y, c.z, 1.0f + d });
}

// ------------------------------------------------------------ using it

// Turns a vector by the rotation.
//
// The textbook formula is q * v * conjugate(q), which means building two
// quaternion products. This is the standard rewrite of it into two cross
// products — same answer, roughly half the work, and it is what every engine
// actually ships.
inline Vec3 rotate(Quat q, Vec3 v) {
    const Vec3 axis_part{ q.x, q.y, q.z };
    const Vec3 t = 2.0f * cross(axis_part, v);
    return v + q.w * t + cross(axis_part, t);
}

// Which way a rotated object is facing. The engine is Y-up with -Z forward,
// so these are just the basis vectors put through the rotation.
inline Vec3 forward_of(Quat q) { return rotate(q, axis::forward); }
inline Vec3 right_of(Quat q)   { return rotate(q, axis::right); }
inline Vec3 up_of(Quat q)      { return rotate(q, axis::up); }

// The angle of the rotation in radians, 0..pi.
inline float angle_of(Quat q) {
    const Quat n = normalize(q);
    return 2.0f * std::acos(clamp(std::fabs(n.w), -1.0f, 1.0f));
}

// How far apart two rotations are, in radians.
inline float angle_between(Quat a, Quat b) {
    return angle_of(conjugate(normalize(a)) * normalize(b));
}

// Back to euler angles, undoing exactly the convention quat_from_euler uses.
// Round-tripping is exact except at the poles, where pitch is straight up or
// straight down and yaw and roll become the same axis — gimbal lock. There the
// roll is reported as zero and all the turn is folded into yaw, which is a
// choice, not a recovery: the information really is gone.
inline Vec3 quat_to_euler(Quat q) {
    const Quat n = normalize(q);

    // These are three entries of the rotation matrix n stands for, computed
    // directly rather than by building the matrix first.
    const float sin_pitch = 2.0f * (n.w * n.x - n.y * n.z);

    // At the poles the usual yaw formula reads two matrix entries that have
    // both gone to zero, and atan2(0, 0) is meaningless. A different row of
    // the same matrix still carries the answer, so the poles read from there.
    // What it recovers is yaw minus roll looking up, and yaw plus roll looking
    // down — the sum, because that is genuinely all that is left.
    if (sin_pitch > 1.0f - 1e-6f) {  // looking straight up
        return { half_pi, std::atan2(2.0f * (n.x * n.y - n.w * n.z),
                                     1.0f - 2.0f * (n.y * n.y + n.z * n.z)), 0.0f };
    }
    if (sin_pitch < -1.0f + 1e-6f) {  // straight down
        return { -half_pi, std::atan2(2.0f * (n.w * n.z - n.x * n.y),
                                      1.0f - 2.0f * (n.y * n.y + n.z * n.z)), 0.0f };
    }

    return { std::asin(clamp(sin_pitch, -1.0f, 1.0f)),
             std::atan2(2.0f * (n.x * n.z + n.w * n.y), 1.0f - 2.0f * (n.x * n.x + n.y * n.y)),
             std::atan2(2.0f * (n.x * n.y + n.w * n.z), 1.0f - 2.0f * (n.x * n.x + n.z * n.z)) };
}

// The rotation that faces `direction`, keeping `up` as upright as it can.
// Both are normalized here, so callers do not have to remember to.
inline Quat quat_look_rotation(Vec3 direction, Vec3 up = axis::up) {
    const float len_sq = length_squared(direction);
    if (len_sq <= epsilon) return quat_identity;

    // Local -Z is forward, so local +Z points the other way.
    const Vec3 z = normalize(-direction);

    Vec3 x_unnormalized = cross(up, z);
    if (length_squared(x_unnormalized) <= 1e-8f) {
        // `up` is parallel to the direction — looking straight up or down, so
        // there is no unique answer. Pick any perpendicular and carry on.
        x_unnormalized = cross(axis::back, z);
        if (length_squared(x_unnormalized) <= 1e-8f) x_unnormalized = cross(axis::right, z);
    }
    const Vec3 x = normalize(x_unnormalized);
    const Vec3 y = cross(z, x);

    // Shepperd's method: turn the three basis vectors into a quaternion by
    // whichever of four formulas divides by the largest number, because
    // dividing by a near-zero one loses all the precision.
    const float trace = x.x + y.y + z.z;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        return { (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s };
    }
    if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
        return { 0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s };
    }
    if (y.y > z.z) {
        const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
        return { (y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s };
    }
    const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
    return { (z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s };
}

// ---------------------------------------------------------- interpolation

// Straight-line blend then renormalize. Cheap, and it follows the same arc as
// slerp — just not at a constant speed, so it eases slightly in the middle.
// For blending animation frames a few milliseconds apart, nobody can tell.
inline Quat nlerp(Quat a, Quat b, float t) {
    // Flip b if it is on the far side, or the blend takes the long way round.
    if (dot(a, b) < 0.0f) b = -b;
    return normalize(a + (b - a) * t);
}

// Constant-speed blend along the shortest arc. Use it when the rotation is
// visible on its own — a camera swinging to a new target, a turret traversing.
inline Quat slerp(Quat a, Quat b, float t) {
    a = normalize(a);
    b = normalize(b);

    float cosine = dot(a, b);
    if (cosine < 0.0f) {  // shortest path
        b = -b;
        cosine = -cosine;
    }

    // Very close together: the sines below both head for zero and the division
    // loses its precision, so fall back to the straight-line blend, which is
    // indistinguishable at this range anyway.
    if (cosine > 1.0f - 1e-5f) return normalize(a + (b - a) * t);

    const float angle = std::acos(clamp(cosine, -1.0f, 1.0f));
    const float sin_angle = std::sin(angle);
    const float weight_a = std::sin((1.0f - t) * angle) / sin_angle;
    const float weight_b = std::sin(t * angle) / sin_angle;
    return a * weight_a + b * weight_b;
}

// Turns at most max_radians toward the target, landing exactly on it rather
// than overshooting. The rotation counterpart of move_toward.
inline Quat rotate_toward(Quat current, Quat target, float max_radians) {
    const float angle = angle_between(current, target);
    if (angle <= max_radians || angle <= epsilon) return normalize(target);
    return slerp(current, target, max_radians / angle);
}

}  // namespace d1

template <>
struct std::formatter<d1::Quat> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }
    auto format(const d1::Quat& q, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "({}, {}, {}, {})", q.x, q.y, q.z, q.w);
    }
};
