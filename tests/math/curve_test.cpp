// tests/math/curve_test.cpp
//
// The two properties worth pinning are the ones people rely on without
// thinking: a Bezier starts and ends at its outer control points, and a
// Catmull-Rom passes through every point it was given. Tangents are checked
// against a numerical derivative, which catches a sign or a factor that the
// endpoints would not.

#include "d1/math/curve.h"
#include "tests/test.h"

#include <vector>

using namespace d1;

namespace {
const Vec3 b0{ 0, 0, 0 }, b1{ 0, 1, 0 }, b2{ 1, 1, 0 }, b3{ 1, 0, 0 };
const std::vector<Vec3> path{ { 0, 0, 0 }, { 2, 1, 0 }, { 4, 0, 0 }, { 6, 2, 0 }, { 8, 0, 0 } };
}  // namespace

D1_TEST(curve_bezier_starts_and_ends_at_its_outer_points) {
    CHECK_NEARLY_EQ(bezier_cubic(b0, b1, b2, b3, 0.0f), b0, 1e-6f);
    CHECK_NEARLY_EQ(bezier_cubic(b0, b1, b2, b3, 1.0f), b3, 1e-6f);
    CHECK_NEARLY_EQ(bezier_quadratic(b0, b1, b2, 0.0f), b0, 1e-6f);
    CHECK_NEARLY_EQ(bezier_quadratic(b0, b1, b2, 1.0f), b2, 1e-6f);
}

D1_TEST(curve_bezier_is_pulled_toward_the_inner_points_without_reaching_them) {
    // Both inner points are at y = 1, and the curve rises toward them but stops
    // short — that "pulled toward, never reaching" is what separates a Bezier
    // from a Catmull-Rom.
    const Vec3 middle = bezier_cubic(b0, b1, b2, b3, 0.5f);
    CHECK_GT(middle.y, 0.6f);
    CHECK_LT(middle.y, 1.0f);
    CHECK_NEAR(middle.x, 0.5f, 1e-5);  // symmetric control points, symmetric curve
}

D1_TEST(curve_bezier_tangents_point_at_the_control_handles) {
    // The tangent at each end aims straight at the neighbouring control point.
    // This is the property that makes joining two Beziers smoothly a matter of
    // keeping three points in a line.
    CHECK_NEARLY_EQ(normalize(bezier_cubic_tangent(b0, b1, b2, b3, 0.0f)),
                    normalize(b1 - b0), 1e-4f);
    CHECK_NEARLY_EQ(normalize(bezier_cubic_tangent(b0, b1, b2, b3, 1.0f)),
                    normalize(b3 - b2), 1e-4f);
}

D1_TEST(curve_tangents_match_a_numerical_derivative) {
    // The check the endpoints cannot make: the tangent has to be the actual
    // rate of change everywhere in between, not only at the ends.
    for (int step = 1; step < 20; ++step) {
        const float t = float(step) / 20.0f;
        const float h = 1e-3f;

        const Vec3 numeric_bezier =
            (bezier_cubic(b0, b1, b2, b3, t + h) - bezier_cubic(b0, b1, b2, b3, t - h)) /
            (2.0f * h);
        CHECK_NEARLY_EQ(numeric_bezier, bezier_cubic_tangent(b0, b1, b2, b3, t), 1e-2f);

        const Vec3 numeric_quad =
            (bezier_quadratic(b0, b1, b2, t + h) - bezier_quadratic(b0, b1, b2, t - h)) /
            (2.0f * h);
        CHECK_NEARLY_EQ(numeric_quad, bezier_quadratic_tangent(b0, b1, b2, t), 1e-2f);

        const Vec3 numeric_cr =
            (catmull_rom(b0, b1, b2, b3, t + h) - catmull_rom(b0, b1, b2, b3, t - h)) /
            (2.0f * h);
        CHECK_NEARLY_EQ(numeric_cr, catmull_rom_tangent(b0, b1, b2, b3, t), 1e-2f);
    }
}

D1_TEST(curve_catmull_rom_passes_through_its_inner_points) {
    // The difference from a Bezier, stated as a test. The outer two points are
    // not on the curve; they only say which way it is heading.
    const Vec3 p0{ 0, 0, 0 }, p1{ 1, 2, 0 }, p2{ 3, 1, 0 }, p3{ 4, 3, 0 };
    CHECK_NEARLY_EQ(catmull_rom(p0, p1, p2, p3, 0.0f), p1, 1e-6f);
    CHECK_NEARLY_EQ(catmull_rom(p0, p1, p2, p3, 1.0f), p2, 1e-6f);
}

D1_TEST(curve_spline_passes_through_every_point_it_was_given) {
    const std::span<const Vec3> points{ path };
    CHECK_EQ(spline_segment_count(path.size()), 4u);

    for (size_t i = 0; i < path.size(); ++i) {
        const float t = float(i) / float(path.size() - 1);
        CHECK_NEARLY_EQ(spline_at(points, t), path[i], 1e-4f);
    }
    // Including the two ends, which have no outside neighbour to lean on.
    CHECK_NEARLY_EQ(spline_at(points, 0.0f), path.front(), 1e-5f);
    CHECK_NEARLY_EQ(spline_at(points, 1.0f), path.back(), 1e-5f);
}

D1_TEST(curve_spline_is_continuous_across_segment_joins) {
    // The end of one segment and the start of the next must be the same point,
    // or the path has a jump in it that a camera would show as a teleport.
    const std::span<const Vec3> points{ path };
    for (size_t segment = 0; segment + 1 < spline_segment_count(path.size()); ++segment) {
        CHECK_NEARLY_EQ(spline_point(points, segment, 1.0f),
                        spline_point(points, segment + 1, 0.0f), 1e-5f);
        // And the direction of travel matches too, which is what makes the
        // join look smooth rather than merely unbroken.
        CHECK_NEARLY_EQ(normalize(spline_tangent(points, segment, 1.0f)),
                        normalize(spline_tangent(points, segment + 1, 0.0f)), 1e-4f);
    }
}

D1_TEST(curve_spline_saturates_and_survives_degenerate_input) {
    const std::span<const Vec3> points{ path };
    CHECK_NEARLY_EQ(spline_at(points, 2.0f), path.back(), 1e-5f);
    CHECK_NEARLY_EQ(spline_at(points, -1.0f), path.front(), 1e-5f);

    // Empty and single-point paths must not read off the end of anything.
    CHECK_EQ(spline_at(std::span<const Vec3>{}, 0.5f), (Vec3{}));
    CHECK_EQ(spline_segment_count(0), 0u);
    CHECK_EQ(spline_segment_count(1), 0u);
    const std::span<const Vec3> single{ path.data(), 1 };
    CHECK_NEARLY_EQ(spline_at(single, 0.5f), path[0], 1e-6f);
    CHECK_EQ(spline_tangent_at(single, 0.5f), (Vec3{}));
}

D1_TEST(curve_length_is_measured_by_sampling) {
    // A Bezier whose control points are all in a line is a straight line, and
    // its length is then exactly the distance between the ends.
    CHECK_NEAR(bezier_cubic_length(Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, Vec3{ 2, 0, 0 },
                                   Vec3{ 3, 0, 0 }),
               3.0f, 1e-3);

    // A curved path is longer than the straight line between its ends, and more
    // samples can only find more of it, never less.
    const std::span<const Vec3> points{ path };
    const float coarse = spline_length(points, 4);
    const float fine = spline_length(points, 64);
    CHECK_GT(coarse, distance(path.front(), path.back()));
    CHECK_GE(fine, coarse - 1e-4f);
    CHECK_EQ(spline_length(std::span<const Vec3>{}), 0.0f);
}

D1_TEST(curve_parameter_is_not_distance) {
    // The trap the header warns about, stated as a test so it stays true: equal
    // steps in t do not cover equal distance. Anything moving along a curve by
    // t alone speeds up and slows down for no visible reason.
    const std::span<const Vec3> points{ path };
    float shortest = 1e9f;
    float longest = 0.0f;
    for (int step = 0; step < 20; ++step) {
        const float a = float(step) / 20.0f;
        const float b = float(step + 1) / 20.0f;
        const float covered = distance(spline_at(points, a), spline_at(points, b));
        shortest = min(shortest, covered);
        longest = max(longest, covered);
    }
    // If t were distance these would be equal. They are not, by a lot.
    CHECK_GT(longest, shortest * 1.5f);
}

D1_TEST(curve_works_on_floats_and_vec2_as_well_as_vec3) {
    // They are templates because the formula is identical, and writing it three
    // times would mean three places for a sign to be wrong.
    CHECK_NEAR(catmull_rom(0.0f, 1.0f, 2.0f, 3.0f, 0.5f), 1.5f, 1e-5);
    CHECK_NEAR(bezier_cubic(0.0f, 0.0f, 1.0f, 1.0f, 0.5f), 0.5f, 1e-5);
    CHECK_NEARLY_EQ(bezier_cubic(Vec2{ 0, 0 }, Vec2{ 0, 1 }, Vec2{ 1, 1 }, Vec2{ 1, 0 }, 1.0f),
                    (Vec2{ 1, 0 }), 1e-6f);
}
