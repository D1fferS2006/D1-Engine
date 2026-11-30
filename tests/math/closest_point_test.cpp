// tests/math/closest_point_test.cpp
//
// "Where on this shape is nearest to that point" is the question most overlap
// tests and all collision response are built on, so the seven-region triangle
// case and the two-segment case get checked against brute force rather than
// only against hand-picked answers.

#include "d1/core/random.h"
#include "d1/math/closest_point.h"
#include "tests/test.h"

using namespace d1;

namespace {
const Triangle tri{ { 0, 0, 0 }, { 2, 0, 0 }, { 0, 2, 0 } };
}  // namespace

D1_TEST(closest_point_on_segment) {
    CHECK_NEARLY_EQ(closest_point_on_segment({ 0, 0, 0 }, { 10, 0, 0 }, { 3, 5, 0 }),
                    (Vec3{ 3, 0, 0 }), 1e-5f);
    // Past the ends it clamps rather than running off along the infinite line.
    CHECK_NEARLY_EQ(closest_point_on_segment({ 0, 0, 0 }, { 10, 0, 0 }, { -5, 1, 0 }),
                    (Vec3{ 0, 0, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_segment({ 0, 0, 0 }, { 10, 0, 0 }, { 99, 1, 0 }),
                    (Vec3{ 10, 0, 0 }), 1e-5f);
    // A segment of zero length is a point.
    CHECK_NEARLY_EQ(closest_point_on_segment({ 4, 4, 4 }, { 4, 4, 4 }, { 0, 0, 0 }),
                    (Vec3{ 4, 4, 4 }), 1e-5f);
}

D1_TEST(closest_point_on_aabb) {
    const AABB box{ { -1, -1, -1 }, { 1, 1, 1 } };
    CHECK_NEARLY_EQ(closest_point_on_aabb(box, Vec3{ 5, 0, 0 }), (Vec3{ 1, 0, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_aabb(box, Vec3{ 5, 5, 5 }), (Vec3{ 1, 1, 1 }), 1e-5f);
    // A point already inside comes back unchanged, not pushed to a face.
    CHECK_NEARLY_EQ(closest_point_on_aabb(box, Vec3{ 0.2f, -0.3f, 0 }),
                    (Vec3{ 0.2f, -0.3f, 0 }), 1e-5f);
    CHECK_NEAR(distance_to(box, Vec3{ 0, 0, 0 }), 0.0f, 1e-6);
    CHECK_NEAR(distance_to(box, Vec3{ 4, 0, 0 }), 3.0f, 1e-5);
}

D1_TEST(closest_point_on_obb_matches_the_rotated_box) {
    const OBB turned{ { 0, 0, 0 }, { 2, 1, 1 }, quat_from_axis_y(radians(90.0f)) };
    // Rotated 90 degrees about Y, the long axis now runs along Z.
    CHECK_NEAR(distance_to(turned, Vec3{ 0, 0, 3 }), 1.0f, 1e-4);
    CHECK_NEAR(distance_to(turned, Vec3{ 3, 0, 0 }), 2.0f, 1e-4);
    CHECK_NEAR(distance_to(turned, Vec3{ 0, 0, 0 }), 0.0f, 1e-5);

    // An unrotated OBB has to agree with the AABB answer exactly.
    const AABB box{ { -1, -2, -3 }, { 1, 2, 3 } };
    const OBB plain = obb_from_aabb(box);
    for (Vec3 p : { Vec3{ 5, 0, 0 }, Vec3{ 0, -9, 2 }, Vec3{ 0.5f, 0.5f, 0.5f } })
        CHECK_NEARLY_EQ(closest_point_on_obb(plain, p), closest_point_on_aabb(box, p), 1e-4f);
}

D1_TEST(closest_point_on_sphere_is_on_the_surface) {
    const Sphere s{ { 0, 0, 0 }, 2.0f };
    CHECK_NEARLY_EQ(closest_point_on_sphere(s, Vec3{ 10, 0, 0 }), (Vec3{ 2, 0, 0 }), 1e-5f);
    // The one shape whose closest point pushes an interior point *out* — that
    // is the shortest way out, which is what collision response wants.
    CHECK_NEARLY_EQ(closest_point_on_sphere(s, Vec3{ 0.5f, 0, 0 }), (Vec3{ 2, 0, 0 }), 1e-5f);
    // Dead centre has no nearest surface point; it must still return one.
    CHECK_NEAR(distance(closest_point_on_sphere(s, Vec3{}), s.center), 2.0f, 1e-5);

    CHECK_NEAR(signed_distance_to(s, Vec3{ 5, 0, 0 }), 3.0f, 1e-5);
    CHECK_NEAR(signed_distance_to(s, Vec3{ 1, 0, 0 }), -1.0f, 1e-5);  // negative inside
}

D1_TEST(closest_point_on_triangle_covers_all_seven_regions) {
    // A triangle splits the space around it into seven regions — three near a
    // corner, three beside an edge, one in front of the face — and the answer
    // is different in every one.
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ -1, -1, 0 }), tri.a, 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ 3, -1, 0 }), tri.b, 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ -1, 3, 0 }), tri.c, 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ 1, -1, 0 }), (Vec3{ 1, 0, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ -1, 1, 0 }), (Vec3{ 0, 1, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ 2, 2, 0 }), (Vec3{ 1, 1, 0 }), 1e-4f);
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ 0.4f, 0.4f, 5 }),
                    (Vec3{ 0.4f, 0.4f, 0 }), 1e-5f);
    // A point already on the triangle stays where it is.
    CHECK_NEARLY_EQ(closest_point_on_triangle(tri, Vec3{ 0.3f, 0.3f, 0 }),
                    (Vec3{ 0.3f, 0.3f, 0 }), 1e-5f);
}

D1_TEST(closest_point_on_triangle_beats_brute_force) {
    // The corner regions are where the easy implementation — project onto the
    // plane, then clamp — goes wrong, and it goes wrong subtly. So the answer
    // is checked against a dense sampling of the whole triangle: nothing
    // sampled may be nearer than what the function returned.
    Random rng(4242);
    for (int i = 0; i < 200; ++i) {
        const Vec3 p{ rng.range(-3, 4), rng.range(-3, 4), rng.range(-2, 2) };
        const float best = distance(closest_point_on_triangle(tri, p), p);

        for (int s = 0; s <= 30; ++s) {
            for (int t = 0; t + s <= 30; ++t) {
                const Vec3 sample = tri.a + (tri.b - tri.a) * (float(s) / 30.0f) +
                                    (tri.c - tri.a) * (float(t) / 30.0f);
                CHECK_LE(best, distance(sample, p) + 1e-3f);
            }
        }
    }
}

D1_TEST(closest_points_on_segments) {
    Vec3 on_a, on_b;

    // Crossing at right angles, one unit apart in Z.
    closest_points_on_segments({ -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 1 }, { 0, 1, 1 }, on_a, on_b);
    CHECK_NEARLY_EQ(on_a, (Vec3{ 0, 0, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(on_b, (Vec3{ 0, 0, 1 }), 1e-5f);

    // Parallel: any pair along the overlap is equally close, so only the
    // distance is pinned down.
    closest_points_on_segments({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 }, on_a, on_b);
    CHECK_NEAR(distance(on_a, on_b), 1.0f, 1e-5);

    // Collinear but disjoint: the nearest pair is the facing endpoints.
    closest_points_on_segments({ 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 }, { 3, 0, 0 }, on_a, on_b);
    CHECK_NEARLY_EQ(on_a, (Vec3{ 1, 0, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(on_b, (Vec3{ 2, 0, 0 }), 1e-5f);

    // Both degenerate.
    closest_points_on_segments({ 0, 0, 0 }, { 0, 0, 0 }, { 2, 0, 0 }, { 2, 0, 0 }, on_a, on_b);
    CHECK_NEARLY_EQ(on_a, (Vec3{}), 1e-5f);
    CHECK_NEARLY_EQ(on_b, (Vec3{ 2, 0, 0 }), 1e-5f);
}

D1_TEST(closest_points_on_segments_beat_brute_force) {
    // The nearest pair is often at an end rather than in the middle, and
    // clamping one segment moves the answer on the other. That interaction is
    // the part worth checking against sampling.
    Random rng(909);
    for (int i = 0; i < 120; ++i) {
        const Vec3 a0{ rng.range(-3, 3), rng.range(-3, 3), rng.range(-3, 3) };
        const Vec3 a1{ rng.range(-3, 3), rng.range(-3, 3), rng.range(-3, 3) };
        const Vec3 b0{ rng.range(-3, 3), rng.range(-3, 3), rng.range(-3, 3) };
        const Vec3 b1{ rng.range(-3, 3), rng.range(-3, 3), rng.range(-3, 3) };

        Vec3 on_a, on_b;
        closest_points_on_segments(a0, a1, b0, b1, on_a, on_b);
        const float best = distance(on_a, on_b);

        // The returned points must lie on their own segments.
        CHECK_LE(distance(closest_point_on_segment(a0, a1, on_a), on_a), 1e-3f);
        CHECK_LE(distance(closest_point_on_segment(b0, b1, on_b), on_b), 1e-3f);

        for (int s = 0; s <= 24; ++s) {
            for (int t = 0; t <= 24; ++t) {
                const Vec3 pa = lerp(a0, a1, float(s) / 24.0f);
                const Vec3 pb = lerp(b0, b1, float(t) / 24.0f);
                CHECK_LE(best, distance(pa, pb) + 1e-3f);
            }
        }
    }
}

D1_TEST(closest_point_on_capsule) {
    const Capsule c{ { 0, -1, 0 }, { 0, 1, 0 }, 0.5f };
    // The axis point, not the surface — most capsule work wants this, because
    // distance to the axis minus the radius is the distance to the capsule.
    CHECK_NEARLY_EQ(closest_point_on_capsule_axis(c, Vec3{ 5, 0, 0 }), (Vec3{}), 1e-5f);
    CHECK_NEARLY_EQ(closest_point_on_capsule_axis(c, Vec3{ 0, 9, 0 }), (Vec3{ 0, 1, 0 }), 1e-5f);

    CHECK_NEAR(distance_to(c, Vec3{ 5, 0, 0 }), 4.5f, 1e-5);
    CHECK_NEAR(distance_to(c, Vec3{ 0, 0, 0 }), 0.0f, 1e-6);   // inside clamps to 0
    CHECK_NEAR(distance_to(c, Vec3{ 0, 3, 0 }), 1.5f, 1e-5);   // past the cap
}
