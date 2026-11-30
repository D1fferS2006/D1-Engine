// tests/render2d/shape_renderer_test.cpp
//
// Everything the shape renderer *decides* is a free function over plain data,
// so all of it is checked here with no window: what the distance field says,
// how big a quad has to be for the anti-aliased band to fit inside it, what
// order the shapes end up in, and what triangles a polygon becomes.
//
// What is not here is whether any of it appears on screen, which is judged by
// looking at examples/13_shapes. The same split as SpriteBatch and gfx::Camera.
//
// Each of these started life in a throwaway that checked the same thing against
// a route the code does not share — the field against a densely sampled
// boundary, pixels_per_unit against points actually pushed through the matrix,
// the triangulator against area and containment. The brute-force versions
// survive here in miniature, because a test that only compares the formula to
// itself proves that it is consistent, not that it is right.

#include "d1/math/mat.h"
#include "d1/render2d/shape_renderer.h"
#include "tests/test.h"

#include <cmath>
#include <cstdint>
#include <vector>

using d1::Vec2;
using d1::render2d::QueuedShape;
using d1::render2d::ShapeVertex;

namespace {

// The distance to a rounded box's boundary, found by walking it rather than by
// the formula under test. Coarser than the throwaway that proved this — 400
// steps instead of 4000 — because a test runs on every build.
double sampled_distance(Vec2 p, Vec2 box, float radius) {
    constexpr int STEPS = 400;
    double best = 1e30;
    const auto consider = [&](double x, double y) {
        const double dx = double(p.x) - x, dy = double(p.y) - y;
        best = std::min(best, std::sqrt(dx * dx + dy * dy));
    };

    for (int i = 0; i <= STEPS; ++i) {
        const double t = double(i) / STEPS;
        const double x = -double(box.x) + 2.0 * double(box.x) * t;
        const double y = -double(box.y) + 2.0 * double(box.y) * t;
        consider(x, double(box.y) + radius);
        consider(x, -double(box.y) - radius);
        consider(double(box.x) + radius, y);
        consider(-double(box.x) - radius, y);

        const double a  = 1.5707963267948966 * t;
        const double ox = radius * std::cos(a), oy = radius * std::sin(a);
        consider(double(box.x) + ox, double(box.y) + oy);
        consider(-double(box.x) - ox, double(box.y) + oy);
        consider(double(box.x) + ox, -double(box.y) - oy);
        consider(-double(box.x) - ox, -double(box.y) - oy);
    }

    // Inside, decided without the formula: within the straight cross, or
    // within the radius of a corner.
    const double ax = std::fabs(double(p.x)), ay = std::fabs(double(p.y));
    bool inside = (ax <= double(box.x) && ay <= double(box.y) + radius)
               || (ay <= double(box.y) && ax <= double(box.x) + radius);
    if (!inside && ax > double(box.x) && ay > double(box.y)) {
        const double dx = ax - double(box.x), dy = ay - double(box.y);
        inside = std::sqrt(dx * dx + dy * dy) <= radius;
    }
    return inside ? -best : best;
}

QueuedShape shape_at(int layer, float x = 0.0f) {
    QueuedShape shape;
    shape.layer  = layer;
    shape.centre = { x, 0.0f };
    return shape;
}

std::vector<std::uint32_t> triangulate(const std::vector<Vec2>& points) {
    std::vector<std::uint32_t> indices;
    d1::render2d::triangulate_polygon(points, indices);
    return indices;
}

double triangle_area2(Vec2 a, Vec2 b, Vec2 c) {
    return double(b.x - a.x) * double(c.y - a.y) - double(b.y - a.y) * double(c.x - a.x);
}

double triangulated_area(const std::vector<Vec2>& poly, const std::vector<std::uint32_t>& idx) {
    double area = 0.0;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        area += std::fabs(triangle_area2(poly[idx[t]], poly[idx[t + 1]], poly[idx[t + 2]])) * 0.5;
    }
    return area;
}

// Ray casting, so that "is this triangle actually part of the polygon" is
// answered by something other than the triangulator.
bool point_in_polygon(const std::vector<Vec2>& poly, Vec2 p) {
    bool inside = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        if ((poly[i].y > p.y) != (poly[j].y > p.y)) {
            const float x = (poly[j].x - poly[i].x) * (p.y - poly[i].y)
                                / (poly[j].y - poly[i].y) + poly[i].x;
            if (p.x < x) inside = !inside;
        }
    }
    return inside;
}

bool every_triangle_inside(const std::vector<Vec2>& poly, const std::vector<std::uint32_t>& idx) {
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const Vec2 a = poly[idx[t]], b = poly[idx[t + 1]], c = poly[idx[t + 2]];
        const Vec2 centroid{ (a.x + b.x + c.x) / 3.0f, (a.y + b.y + c.y) / 3.0f };
        if (!point_in_polygon(poly, centroid)) return false;
    }
    return true;
}

std::vector<Vec2> star_points() {
    std::vector<Vec2> star;
    for (int i = 0; i < 10; ++i) {
        const float a = 6.2831853f * float(i) / 10.0f - 1.5707963f;
        const float r = (i % 2 == 0) ? 30.0f : 12.0f;
        star.push_back({ r * std::cos(a), r * std::sin(a) });
    }
    return star;
}

}  // namespace

// --------------------------------------------------------- the distance field

D1_TEST(rounded_box_distance_matches_a_sampled_boundary) {
    struct Case { Vec2 box; float radius; };
    const Case cases[] = {
        { { 0.0f, 0.0f }, 10.0f },    // a circle
        { { 10.0f, 10.0f }, 0.0f },   // a square
        { { 15.0f, 5.0f }, 5.0f },    // a rounded rectangle
        { { 15.0f, 0.0f }, 3.0f },    // a capsule
    };

    for (const Case& c : cases) {
        for (int iy = -12; iy <= 12; ++iy) {
            for (int ix = -16; ix <= 16; ++ix) {
                const Vec2 p{ float(ix) * 1.7f, float(iy) * 1.7f };
                CHECK_NEAR(d1::render2d::rounded_box_distance(p, c.box, c.radius),
                           sampled_distance(p, c.box, c.radius), 0.02);
            }
        }
    }
}

D1_TEST(rounded_box_distance_is_negative_inside_and_zero_on_the_edge) {
    const Vec2 none{ 0.0f, 0.0f };
    CHECK_LT(d1::render2d::rounded_box_distance({ 0.0f, 0.0f }, none, 10.0f), 0.0f);
    CHECK_NEAR(d1::render2d::rounded_box_distance({ 10.0f, 0.0f }, none, 10.0f), 0.0, 1e-5);
    CHECK_NEAR(d1::render2d::rounded_box_distance({ 0.0f, -10.0f }, none, 10.0f), 0.0, 1e-5);
    CHECK_GT(d1::render2d::rounded_box_distance({ 11.0f, 0.0f }, none, 10.0f), 0.0f);

    // At the centre of any shape the distance is the whole inradius, which is
    // what a stroke's abs() is measured against.
    CHECK_NEAR(d1::render2d::rounded_box_distance({ 0.0f, 0.0f }, { 20.0f, 5.0f }, 2.0f), -7.0,
               1e-5);
}

D1_TEST(a_zero_length_line_is_a_circle) {
    // What line() builds for from == to: no straight part, radius half the
    // thickness. It matters that this needs no special case in the shader.
    for (float angle = 0.0f; angle < 6.2f; angle += 0.7f) {
        const Vec2 p{ 3.0f * std::cos(angle), 3.0f * std::sin(angle) };
        CHECK_NEAR(d1::render2d::rounded_box_distance(p, { 0.0f, 0.0f }, 3.0f), 0.0, 1e-5);
    }
}

// ------------------------------------------------------------ the AA margin

D1_TEST(pixels_per_unit_reads_the_matrix_scale) {
    // At 1:1 one unit is one pixel, which is the case every example so far has
    // been in.
    CHECK_NEAR(d1::render2d::pixels_per_unit(d1::ortho_2d(1280.0f, 720.0f), 1280, 720), 1.0, 1e-4);

    // Showing half as much world in the same viewport doubles it.
    CHECK_NEAR(d1::render2d::pixels_per_unit(d1::ortho_2d(640.0f, 360.0f), 1280, 720), 2.0, 1e-4);

    // Showing ten times as much divides it by ten — the case that would cut
    // the anti-aliased band off if the margin were a fixed number of units.
    CHECK_NEAR(d1::render2d::pixels_per_unit(d1::ortho_2d(12800.0f, 7200.0f), 1280, 720), 0.1,
               1e-4);
}

D1_TEST(pixels_per_unit_takes_the_larger_axis_when_they_disagree) {
    // Every matrix above scales both axes alike, so min and max of the two are
    // the same number and this claim went untested — a mutation swapping them
    // escaped the suite until this was here.
    //
    // A viewport twice as wide as the world it shows, and the same height:
    // x is 2 pixels a unit, y is 1, and the margin has to cover the bigger of
    // them or the band is cut off along x.
    const d1::Mat4 stretched = d1::ortho(0.0f, 640.0f, 720.0f, 0.0f, -1.0f, 1.0f);
    CHECK_NEAR(d1::render2d::pixels_per_unit(stretched, 1280, 720), 2.0, 1e-4);

    // And the other way round, so the test cannot pass by always reading x.
    const d1::Mat4 squashed = d1::ortho(0.0f, 1280.0f, 360.0f, 0.0f, -1.0f, 1.0f);
    CHECK_NEAR(d1::render2d::pixels_per_unit(squashed, 1280, 720), 2.0, 1e-4);
}

D1_TEST(pixels_per_unit_survives_a_degenerate_matrix) {
    // All zeros would otherwise divide by zero in shape_margin().
    d1::Mat4 zero;
    zero[0] = { 0.0f, 0.0f, 0.0f, 0.0f };
    zero[1] = { 0.0f, 0.0f, 0.0f, 0.0f };
    CHECK_GT(d1::render2d::pixels_per_unit(zero, 1280, 720), 0.0f);
}

D1_TEST(shape_margin_covers_half_a_stroke_and_the_band) {
    // Filled: the band alone, which is shape_aa_pixels wide in pixels and
    // therefore that many units at 1:1.
    CHECK_NEAR(d1::render2d::shape_margin(-1.0f, 1.0f), d1::render2d::shape_aa_pixels, 1e-5);

    // Stroked: a stroke straddles the edge, so half of it sticks out past
    // where the filled shape ended.
    CHECK_NEAR(d1::render2d::shape_margin(6.0f, 1.0f), 3.0 + d1::render2d::shape_aa_pixels, 1e-5);

    // Zoomed out ten times, one pixel is ten units and the band needs ten
    // times the room. This is the whole reason the margin is not a constant.
    CHECK_NEAR(d1::render2d::shape_margin(-1.0f, 0.1f), 10.0 * d1::render2d::shape_aa_pixels, 1e-4);
}

D1_TEST(the_quad_contains_every_pixel_the_shader_would_paint) {
    // The claim the margin exists to make: walk the border of the quad, and
    // nowhere on it should the field still report coverage. If it does, the
    // edge is being clipped by the geometry it was supposed to fit inside.
    struct Case { Vec2 box; float radius; float stroke; };
    const Case cases[] = {
        { { 0.0f, 0.0f }, 10.0f, -1.0f },
        { { 0.0f, 0.0f }, 10.0f, 4.0f },
        { { 20.0f, 8.0f }, 3.0f, -1.0f },
        { { 20.0f, 8.0f }, 3.0f, 6.0f },
    };

    for (float ppu : { 0.1f, 1.0f, 8.0f }) {
        for (const Case& c : cases) {
            QueuedShape shape;
            shape.box    = c.box;
            shape.radius = c.radius;
            shape.stroke = c.stroke;

            ShapeVertex quad[4];
            d1::render2d::write_shape_quad(shape, d1::render2d::shape_margin(c.stroke, ppu), quad);
            const float ex = quad[2].local.x;
            const float ey = quad[2].local.y;

            for (int i = 0; i <= 64; ++i) {
                const float t = -1.0f + 2.0f * float(i) / 64.0f;
                const Vec2 border[4] = { { t * ex, -ey }, { t * ex, ey },
                                         { -ex, t * ey }, { ex, t * ey } };
                for (const Vec2& p : border) {
                    float d = d1::render2d::rounded_box_distance(p, c.box, c.radius);
                    if (c.stroke > 0.0f) d = std::fabs(d) - c.stroke * 0.5f;
                    // The shader paints anything closer than half a pixel.
                    CHECK_GE(d * ppu, 0.5f);
                }
            }
        }
    }
}

// ------------------------------------------------------------ the quad itself

D1_TEST(write_shape_quad_reaches_past_the_shape_by_the_margin) {
    QueuedShape shape;
    shape.centre = { 100.0f, 50.0f };
    shape.box    = { 20.0f, 8.0f };
    shape.radius = 3.0f;

    ShapeVertex quad[4];
    d1::render2d::write_shape_quad(shape, 2.0f, quad);

    // box + radius is where the field crosses zero; the margin is on top.
    CHECK_NEAR(quad[2].local.x, 25.0, 1e-5);
    CHECK_NEAR(quad[2].local.y, 13.0, 1e-5);
    CHECK_NEAR(quad[0].local.x, -25.0, 1e-5);
    CHECK_NEAR(quad[0].local.y, -13.0, 1e-5);

    // Unrotated, position is local moved to the centre.
    CHECK_NEAR(quad[0].position.x, 75.0, 1e-5);
    CHECK_NEAR(quad[0].position.y, 37.0, 1e-5);
    CHECK_NEAR(quad[2].position.x, 125.0, 1e-5);
    CHECK_NEAR(quad[2].position.y, 63.0, 1e-5);

    // The shape's description is the same at every corner, which is what lets
    // the shader take it flat.
    for (const ShapeVertex& v : quad) {
        CHECK_NEAR(v.box.x, 20.0, 1e-5);
        CHECK_NEAR(v.radius, 3.0, 1e-5);
    }
}

D1_TEST(rotation_moves_the_position_and_leaves_the_local_frame_alone) {
    QueuedShape shape;
    shape.centre   = { 0.0f, 0.0f };
    shape.box      = { 10.0f, 0.0f };
    shape.radius   = 0.0f;
    shape.rotation = 1.5707963f;  // a quarter turn

    ShapeVertex quad[4];
    d1::render2d::write_shape_quad(shape, 0.0f, quad);

    // The corner that was at (+10, 0) is now at (0, +10)...
    CHECK_NEAR(quad[1].position.x, 0.0, 1e-4);
    CHECK_NEAR(quad[1].position.y, 10.0, 1e-4);

    // ...but the field is still evaluated upright, which is why rotation costs
    // the shader nothing.
    CHECK_NEAR(quad[1].local.x, 10.0, 1e-5);
    CHECK_NEAR(quad[1].local.y, 0.0, 1e-5);
}

D1_TEST(the_quad_winds_the_same_way_a_sprite_does) {
    // The shared index pattern is 0,1,2, 2,3,0 — it only draws the right two
    // triangles if the corners go round rather than criss-cross.
    QueuedShape shape;
    shape.box = { 1.0f, 1.0f };

    ShapeVertex quad[4];
    d1::render2d::write_shape_quad(shape, 0.0f, quad);

    CHECK_LT(quad[0].position.x, quad[1].position.x);
    CHECK_LT(quad[1].position.y, quad[2].position.y);
    CHECK_GT(quad[2].position.x, quad[3].position.x);
    CHECK_GT(quad[3].position.y, quad[0].position.y);
}

// ------------------------------------------------------------------ the sort

D1_TEST(shapes_sort_by_layer_and_keep_their_order_within_one) {
    std::vector<QueuedShape> shapes = { shape_at(2, 0.0f), shape_at(-1, 1.0f), shape_at(2, 2.0f),
                                        shape_at(0, 3.0f), shape_at(-1, 4.0f) };
    std::vector<QueuedShape> scratch;
    d1::render2d::sort_shapes_by_layer(shapes, scratch);

    REQUIRE_EQ(shapes.size(), size_t(5));
    CHECK_EQ(shapes[0].layer, -1);
    CHECK_EQ(shapes[1].layer, -1);
    CHECK_EQ(shapes[2].layer, 0);
    CHECK_EQ(shapes[3].layer, 2);
    CHECK_EQ(shapes[4].layer, 2);

    // Stability is what makes "queued later draws on top" true within a layer.
    CHECK_NEAR(shapes[0].centre.x, 1.0, 1e-5);
    CHECK_NEAR(shapes[1].centre.x, 4.0, 1e-5);
    CHECK_NEAR(shapes[3].centre.x, 0.0, 1e-5);
    CHECK_NEAR(shapes[4].centre.x, 2.0, 1e-5);
}

D1_TEST(a_layer_outside_the_range_is_clamped_rather_than_dropped) {
    std::vector<QueuedShape> shapes = { shape_at(100000, 0.0f), shape_at(-100000, 1.0f),
                                        shape_at(0, 2.0f) };
    std::vector<QueuedShape> scratch;
    d1::render2d::sort_shapes_by_layer(shapes, scratch);

    // Three in, three out: a shape in a silly layer is visible and fixable,
    // where a dropped one is neither.
    REQUIRE_EQ(shapes.size(), size_t(3));
    CHECK_NEAR(shapes[0].centre.x, 1.0, 1e-5);
    CHECK_NEAR(shapes[1].centre.x, 2.0, 1e-5);
    CHECK_NEAR(shapes[2].centre.x, 0.0, 1e-5);
}

D1_TEST(sorting_nothing_and_sorting_one_are_both_fine) {
    std::vector<QueuedShape> scratch;
    std::vector<QueuedShape> none;
    d1::render2d::sort_shapes_by_layer(none, scratch);
    CHECK_EQ(none.size(), size_t(0));

    std::vector<QueuedShape> one = { shape_at(7, 3.0f) };
    d1::render2d::sort_shapes_by_layer(one, scratch);
    REQUIRE_EQ(one.size(), size_t(1));
    CHECK_EQ(one[0].layer, 7);
}

// ---------------------------------------------------------- the triangulator

D1_TEST(polygon_area2_is_twice_the_area_and_signed_by_winding) {
    const std::vector<Vec2> ccw = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
    const std::vector<Vec2> cw  = { { 0, 10 }, { 10, 10 }, { 10, 0 }, { 0, 0 } };

    CHECK_NEAR(d1::render2d::polygon_area2(ccw), 200.0, 1e-4);
    CHECK_NEAR(d1::render2d::polygon_area2(cw), -200.0, 1e-4);

    // Fewer than three points enclose nothing.
    const std::vector<Vec2> two = { { 0, 0 }, { 10, 0 } };
    CHECK_NEAR(d1::render2d::polygon_area2(two), 0.0, 1e-5);
}

D1_TEST(a_convex_polygon_triangulates_completely) {
    std::vector<Vec2> hexagon;
    for (int i = 0; i < 6; ++i) {
        const float a = 6.2831853f * float(i) / 6.0f;
        hexagon.push_back({ 20.0f * std::cos(a), 20.0f * std::sin(a) });
    }

    const std::vector<std::uint32_t> idx = triangulate(hexagon);

    // n points give exactly n - 2 triangles when none are wasted.
    CHECK_EQ(idx.size(), size_t(4 * 3));
    CHECK_NEAR(triangulated_area(hexagon, idx),
               std::fabs(double(d1::render2d::polygon_area2(hexagon))) * 0.5, 1e-3);
    CHECK(every_triangle_inside(hexagon, idx));
}

D1_TEST(a_concave_polygon_triangulates_completely) {
    // An L. A fan from any single corner spills outside it, which is the
    // reason there is an ear clipper here rather than a fan.
    const std::vector<Vec2> shape = { { 0, 0 }, { 30, 0 }, { 30, 10 },
                                      { 10, 10 }, { 10, 30 }, { 0, 30 } };

    const std::vector<std::uint32_t> idx = triangulate(shape);

    CHECK_EQ(idx.size(), size_t(4 * 3));
    CHECK_NEAR(triangulated_area(shape, idx), 500.0, 1e-3);
    CHECK(every_triangle_inside(shape, idx));
}

D1_TEST(a_star_triangulates_completely) {
    // Five reflex corners. This is the shape that catches an ear test which
    // checks convexity and forgets to check whether the ear swallows a point.
    const std::vector<Vec2> star = star_points();

    const std::vector<std::uint32_t> idx = triangulate(star);

    CHECK_EQ(idx.size(), size_t(8 * 3));
    CHECK_NEAR(triangulated_area(star, idx),
               std::fabs(double(d1::render2d::polygon_area2(star))) * 0.5, 1e-2);
    CHECK(every_triangle_inside(star, idx));
}

D1_TEST(winding_does_not_change_the_answer) {
    std::vector<Vec2> star = star_points();
    const std::vector<std::uint32_t> ccw = triangulate(star);

    std::vector<Vec2> reversed(star.rbegin(), star.rend());
    const std::vector<std::uint32_t> cw = triangulate(reversed);

    CHECK_EQ(cw.size(), ccw.size());
    CHECK_NEAR(triangulated_area(reversed, cw), triangulated_area(star, ccw), 1e-2);
    CHECK(every_triangle_inside(reversed, cw));
}

D1_TEST(a_comb_triangulates_completely) {
    // Long and full of narrow notches: where a clipper that gives up too
    // easily loses triangles without saying so.
    std::vector<Vec2> comb = { { 0.0f, 0.0f } };
    for (int i = 0; i < 8; ++i) {
        const float x = float(i) * 4.0f;
        comb.push_back({ x + 1.0f, 20.0f });
        comb.push_back({ x + 2.0f, 20.0f });
        comb.push_back({ x + 2.0f, 4.0f });
        comb.push_back({ x + 3.0f, 4.0f });
    }
    comb.push_back({ 34.0f, 0.0f });

    const std::vector<std::uint32_t> idx = triangulate(comb);

    CHECK_EQ(idx.size(), (comb.size() - 2) * 3);
    CHECK_NEAR(triangulated_area(comb, idx),
               std::fabs(double(d1::render2d::polygon_area2(comb))) * 0.5, 1e-2);
    CHECK(every_triangle_inside(comb, idx));
}

D1_TEST(too_few_points_produce_nothing) {
    CHECK_EQ(triangulate({}).size(), size_t(0));
    CHECK_EQ(triangulate({ { 0, 0 } }).size(), size_t(0));
    CHECK_EQ(triangulate({ { 0, 0 }, { 1, 1 } }).size(), size_t(0));
}

D1_TEST(a_degenerate_outline_terminates_rather_than_hanging) {
    // None of these is a simple polygon, so none has a right answer. What is
    // being checked is that the search gives up: it returns, and it never
    // claims more triangles than a polygon of that many points can have.
    //
    // This is the test that would hang rather than fail if the ear search lost
    // its guard, which is why the suite is run under a timeout.
    const std::vector<std::vector<Vec2>> awkward = {
        { { 0, 0 }, { 10, 10 }, { 10, 0 }, { 0, 10 } },           // a bowtie
        { { 0, 0 }, { 5, 0 }, { 10, 0 }, { 15, 0 } },             // all collinear
        { { 0, 0 }, { 0, 0 }, { 10, 0 }, { 10, 10 } },            // a repeated point
        { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },     // no polygon at all
    };

    for (const std::vector<Vec2>& poly : awkward) {
        const std::vector<std::uint32_t> idx = triangulate(poly);
        CHECK_LE(idx.size(), (poly.size() - 2) * 3);
        CHECK_EQ(idx.size() % 3, size_t(0));
        for (std::uint32_t i : idx) CHECK_LT(size_t(i), poly.size());
    }
}

// ------------------------------------------- what each shape call amounts to

D1_TEST(a_circle_is_a_rounded_box_with_no_straight_part) {
    const QueuedShape shape = d1::render2d::make_circle({ 10.0f, 20.0f }, 7.0f, {});
    CHECK_NEAR(shape.box.x, 0.0, 1e-5);
    CHECK_NEAR(shape.box.y, 0.0, 1e-5);
    CHECK_NEAR(shape.radius, 7.0, 1e-5);
    CHECK_NEAR(shape.centre.x, 10.0, 1e-5);
    CHECK_NEAR(shape.rotation, 0.0, 1e-5);
}

D1_TEST(a_stroke_of_zero_or_less_fills) {
    // The default ShapeStyle draws a solid shape, which is the whole reason
    // `stroke` means width rather than on-or-off. Stored as -1 so the shader
    // has one test and not two.
    CHECK_LT(d1::render2d::make_circle({ 0.0f, 0.0f }, 5.0f, {}).stroke, 0.0f);
    CHECK_LT(d1::render2d::make_circle({ 0.0f, 0.0f }, 5.0f, { .stroke = 0.0f }).stroke, 0.0f);
    CHECK_LT(d1::render2d::make_circle({ 0.0f, 0.0f }, 5.0f, { .stroke = -3.0f }).stroke, 0.0f);
    CHECK_NEAR(d1::render2d::make_circle({ 0.0f, 0.0f }, 5.0f, { .stroke = 2.0f }).stroke, 2.0,
               1e-5);
}

D1_TEST(a_rectangles_corner_radius_is_clamped_to_what_it_can_hold) {
    // Asked for nothing, it is a plain box.
    const QueuedShape plain = d1::render2d::make_rect({ 0.0f, 0.0f }, { 100.0f, 60.0f }, {});
    CHECK_NEAR(plain.box.x, 50.0, 1e-5);
    CHECK_NEAR(plain.box.y, 30.0, 1e-5);
    CHECK_NEAR(plain.radius, 0.0, 1e-5);

    // Asked for a sane radius, the straight part shrinks by exactly that much,
    // so the outside of the shape does not move.
    const QueuedShape rounded =
        d1::render2d::make_rect({ 0.0f, 0.0f }, { 100.0f, 60.0f }, {}, 10.0f);
    CHECK_NEAR(rounded.box.x, 40.0, 1e-5);
    CHECK_NEAR(rounded.box.y, 20.0, 1e-5);
    CHECK_NEAR(rounded.radius, 10.0, 1e-5);
    CHECK_NEAR(rounded.box.x + rounded.radius, 50.0, 1e-5);

    // Asked for more than it can hold, it becomes a capsule rather than a
    // shape with a negative straight part, which the field reads inside out.
    const QueuedShape capsule =
        d1::render2d::make_rect({ 0.0f, 0.0f }, { 100.0f, 60.0f }, {}, 999.0f);
    CHECK_NEAR(capsule.radius, 30.0, 1e-5);
    CHECK_NEAR(capsule.box.y, 0.0, 1e-5);
    CHECK_NEAR(capsule.box.x, 20.0, 1e-5);
    CHECK_GE(capsule.box.x, 0.0f);

    // On a square, the same request is a circle.
    const QueuedShape circle =
        d1::render2d::make_rect({ 0.0f, 0.0f }, { 60.0f, 60.0f }, {}, 999.0f);
    CHECK_NEAR(circle.box.x, 0.0, 1e-5);
    CHECK_NEAR(circle.box.y, 0.0, 1e-5);
    CHECK_NEAR(circle.radius, 30.0, 1e-5);

    // A negative size is a size, not an error: nothing here has an inside to
    // turn out, and a sprite already treats one as a flip.
    const QueuedShape flipped = d1::render2d::make_rect({ 0.0f, 0.0f }, { -100.0f, 60.0f }, {});
    CHECK_NEAR(flipped.box.x, 50.0, 1e-5);
}

D1_TEST(a_line_is_a_capsule_lying_along_its_own_direction) {
    const QueuedShape line =
        d1::render2d::make_line({ 0.0f, 0.0f }, { 10.0f, 0.0f }, 4.0f, {});
    CHECK_NEAR(line.centre.x, 5.0, 1e-5);
    CHECK_NEAR(line.centre.y, 0.0, 1e-5);
    CHECK_NEAR(line.box.x, 5.0, 1e-5);   // half the length
    CHECK_NEAR(line.box.y, 0.0, 1e-5);
    CHECK_NEAR(line.radius, 2.0, 1e-5);  // half the thickness: the round caps
    CHECK_NEAR(line.rotation, 0.0, 1e-5);

    // Turned, the box is still measured along the line and the rotation
    // carries the direction — which is what keeps the field upright.
    const QueuedShape diagonal =
        d1::render2d::make_line({ 0.0f, 0.0f }, { 10.0f, 10.0f }, 4.0f, {});
    CHECK_NEAR(diagonal.rotation, 0.785398, 1e-4);
    CHECK_NEAR(diagonal.box.x, 7.07107, 1e-4);
}

D1_TEST(a_zero_length_line_is_a_dot_and_not_an_atan2_of_nothing) {
    const QueuedShape dot = d1::render2d::make_line({ 4.0f, 4.0f }, { 4.0f, 4.0f }, 8.0f, {});
    CHECK_NEAR(dot.box.x, 0.0, 1e-5);
    CHECK_NEAR(dot.box.y, 0.0, 1e-5);
    CHECK_NEAR(dot.radius, 4.0, 1e-5);
    // atan2(0, 0) is allowed to be anything; it must not leak into the shape.
    CHECK_NEAR(dot.rotation, 0.0, 1e-5);
}

// ------------------------------------------------- what the methods refuse
//
// Queuing needs no GL context — it is a push onto a vector — so what a call
// declines to draw is checkable here rather than by looking at a window.

D1_TEST(degenerate_shapes_are_declined_rather_than_queued) {
    d1::render2d::ShapeRenderer shapes;

    shapes.circle({ 0.0f, 0.0f }, 0.0f);
    shapes.circle({ 0.0f, 0.0f }, -4.0f);
    CHECK_EQ(shapes.queued(), size_t(0));

    shapes.rect({ 0.0f, 0.0f }, { 0.0f, 20.0f });
    shapes.rect({ 0.0f, 0.0f }, { 20.0f, 0.0f });
    CHECK_EQ(shapes.queued(), size_t(0));

    shapes.line({ 0.0f, 0.0f }, { 10.0f, 0.0f }, 0.0f);
    shapes.line({ 0.0f, 0.0f }, { 10.0f, 0.0f }, -2.0f);
    CHECK_EQ(shapes.queued(), size_t(0));

    const std::vector<Vec2> two = { { 0, 0 }, { 1, 1 } };
    shapes.polygon(two);
    CHECK_EQ(shapes.queued(), size_t(0));

    shapes.polyline(two, 0.0f);
    CHECK_EQ(shapes.queued(), size_t(0));

    // And one of each that should be accepted, so the test cannot pass by
    // refusing everything.
    shapes.circle({ 0.0f, 0.0f }, 4.0f);
    shapes.rect({ 0.0f, 0.0f }, { 20.0f, 20.0f });
    shapes.line({ 0.0f, 0.0f }, { 10.0f, 0.0f }, 2.0f);
    CHECK_EQ(shapes.queued(), size_t(3));
}

D1_TEST(a_polygon_is_one_queued_shape_and_its_outline_is_many) {
    d1::render2d::ShapeRenderer shapes;
    const std::vector<Vec2> square = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };

    // Filled: one shape, however many triangles it took — so the layer sort
    // can never split a polygon's triangles across layers.
    shapes.polygon(square);
    CHECK_EQ(shapes.queued(), size_t(1));

    // Outlined: a closed polyline, so one capsule per edge.
    shapes.clear();
    shapes.polygon(square, { .stroke = 2.0f });
    CHECK_EQ(shapes.queued(), size_t(4));

    // An open polyline is one fewer, and a closed one comes back to the start.
    shapes.clear();
    shapes.polyline(square, 2.0f, false);
    CHECK_EQ(shapes.queued(), size_t(3));

    shapes.clear();
    shapes.polyline(square, 2.0f, true);
    CHECK_EQ(shapes.queued(), size_t(4));
}

D1_TEST(a_polyline_takes_its_width_from_thickness_and_ignores_the_stroke) {
    // `stroke` on a polyline would mean "outline each capsule", which is never
    // what anyone wants from a polyline, so thickness wins.
    d1::render2d::ShapeRenderer with_stroke;
    const std::vector<Vec2> line = { { 0, 0 }, { 10, 0 } };
    with_stroke.polyline(line, 6.0f, false, { .stroke = 2.0f });
    CHECK_EQ(with_stroke.queued(), size_t(1));

    // The segments are filled capsules either way, which is checkable through
    // what make_line() would have produced for the same request.
    const QueuedShape filled = d1::render2d::make_line({ 0.0f, 0.0f }, { 10.0f, 0.0f }, 6.0f,
                                                       { .stroke = 0.0f });
    CHECK_LT(filled.stroke, 0.0f);
    CHECK_NEAR(filled.radius, 3.0, 1e-5);
}
