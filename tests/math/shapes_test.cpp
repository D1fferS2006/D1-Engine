// tests/math/shapes_test.cpp
//
// The shapes themselves and the queries that belong to one shape alone. The
// tests *between* shapes are in intersect_test.cpp.

#include "d1/math/shapes.h"
#include "tests/test.h"

using namespace d1;

D1_TEST(shape_ray_basics) {
    const Ray r{ { 1, 2, 3 }, axis::forward };
    CHECK_EQ(ray_at(r, 0.0f), (Vec3{ 1, 2, 3 }));
    CHECK_EQ(ray_at(r, 5.0f), (Vec3{ 1, 2, -2 }));

    // Direction is unit length, which is what makes a hit distance mean metres
    // rather than some parameter nobody can interpret.
    const Ray built = ray_from_points({ 0, 0, 0 }, { 10, 0, 0 });
    CHECK_NEAR(length(built.direction), 1.0f, 1e-6);
    CHECK_NEARLY_EQ(ray_at(built, 3.0f), (Vec3{ 3, 0, 0 }), 1e-5f);
}

D1_TEST(shape_aabb_measurements) {
    const AABB box{ { -1, -2, -3 }, { 1, 2, 3 } };
    CHECK_EQ(center(box), (Vec3{}));
    CHECK_EQ(size(box), (Vec3{ 2, 4, 6 }));
    CHECK_EQ(half_size(box), (Vec3{ 1, 2, 3 }));
    CHECK_NEAR(volume(box), 48.0f, 1e-3);
    CHECK_NEAR(surface_area(box), 2.0f * (8 + 24 + 12), 1e-3);
    CHECK(is_valid(box));

    CHECK_EQ(aabb_from_center_size({ 5, 0, 0 }, { 2, 2, 2 }),
             (AABB{ { 4, -1, -1 }, { 6, 1, 1 } }));
    // Corners given the wrong way round get sorted out rather than producing
    // an inside-out box.
    CHECK_EQ(aabb_from_min_max({ 1, 1, 1 }, { -1, -1, -1 }),
             (AABB{ { -1, -1, -1 }, { 1, 1, 1 } }));
}

D1_TEST(shape_aabb_empty_accumulates_correctly) {
    // Built inside out, so the first point snaps it shut rather than dragging
    // the origin in. Bounds over an empty list must contain nothing.
    AABB bounds = aabb_empty();
    CHECK(!is_valid(bounds));

    bounds = expand(bounds, Vec3{ 5, 5, 5 });
    CHECK(is_valid(bounds));
    CHECK_EQ(bounds, (AABB{ { 5, 5, 5 }, { 5, 5, 5 } }));  // not stretched to the origin

    bounds = expand(bounds, Vec3{ 1, 7, 3 });
    CHECK_EQ(bounds, (AABB{ { 1, 5, 3 }, { 5, 7, 5 } }));
}

D1_TEST(shape_aabb_contains_and_combines) {
    const AABB box{ { -1, -1, -1 }, { 1, 1, 1 } };
    CHECK(contains(box, Vec3{}));
    CHECK(contains(box, Vec3{ 1, 1, 1 }));      // the surface counts as inside
    CHECK(!contains(box, Vec3{ 1.001f, 0, 0 }));

    CHECK(contains(box, AABB{ { -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f } }));
    CHECK(contains(box, box));
    CHECK(!contains(box, AABB{ { 0, 0, 0 }, { 2, 1, 1 } }));

    CHECK_EQ(merge(box, AABB{ { 0, 0, 0 }, { 5, 1, 1 } }),
             (AABB{ { -1, -1, -1 }, { 5, 1, 1 } }));
    CHECK_EQ(grow(box, 1.0f), (AABB{ { -2, -2, -2 }, { 2, 2, 2 } }));
}

D1_TEST(shape_aabb_corners) {
    const AABB box{ { 0, 0, 0 }, { 1, 2, 3 } };
    const auto c = corners(box);
    // Every corner is on the box, and between them they reach both extremes on
    // every axis.
    AABB rebuilt = aabb_empty();
    for (Vec3 p : c) {
        CHECK(contains(box, p));
        rebuilt = expand(rebuilt, p);
    }
    CHECK_EQ(rebuilt, box);
}

D1_TEST(shape_transform_aabb_encloses_the_transformed_box) {
    const AABB box{ { -1, -1, -1 }, { 1, 1, 1 } };
    const Mat4 m = mat4_trs({ 5, 0, 0 }, quat_from_euler(0.4f, 0.9f, -0.3f), { 2, 1, 0.5f });
    const AABB fitted = transform_aabb(m, box);

    // Every transformed corner has to land inside the result.
    for (Vec3 corner : corners(box)) {
        const Vec3 moved = transform_point(m, corner);
        CHECK(contains(grow(fitted, 1e-4f), moved));
    }

    // A pure translation must not inflate it at all — that is the case where a
    // sloppy implementation quietly grows the box every frame.
    CHECK_NEARLY_EQ(size(transform_aabb(mat4_translation({ 10, 0, 0 }), box)), size(box), 1e-5f);
}

D1_TEST(shape_sphere) {
    const Sphere s{ { 1, 0, 0 }, 2.0f };
    CHECK(contains(s, Vec3{ 1, 0, 0 }));
    CHECK(contains(s, Vec3{ 3, 0, 0 }));       // the surface counts
    CHECK(!contains(s, Vec3{ 3.1f, 0, 0 }));

    CHECK_EQ(aabb_from_sphere(s), (AABB{ { -1, -2, -2 }, { 3, 2, 2 } }));

    // The sphere around a cube reaches its corners, so it is looser than the
    // box was — half the diagonal, not half the side.
    const Sphere around = sphere_from_aabb(AABB{ { -1, -1, -1 }, { 1, 1, 1 } });
    CHECK_NEAR(around.radius, std::sqrt(3.0f), 1e-5);
}

D1_TEST(shape_plane_sign_convention) {
    const Plane ground = plane_from_point_normal({ 0, 0, 0 }, axis::up);
    CHECK_NEARLY_EQ(ground.normal, axis::up, 1e-6f);
    CHECK_NEAR(ground.distance, 0.0f, 1e-6);

    // Positive in front — the side the normal points to. Everything else here
    // assumes this sign.
    CHECK_NEAR(signed_distance(ground, Vec3{ 0, 3, 0 }), 3.0f, 1e-5);
    CHECK_NEAR(signed_distance(ground, Vec3{ 0, -3, 0 }), -3.0f, 1e-5);
    CHECK_NEAR(signed_distance(ground, Vec3{ 7, 0, -2 }), 0.0f, 1e-5);

    const Plane raised = plane_from_point_normal({ 0, 5, 0 }, axis::up);
    CHECK_NEAR(raised.distance, 5.0f, 1e-5);
    CHECK_NEAR(signed_distance(raised, Vec3{ 0, 7, 0 }), 2.0f, 1e-5);

    CHECK_NEARLY_EQ(project_onto(raised, Vec3{ 3, 9, -1 }), (Vec3{ 3, 5, -1 }), 1e-5f);

    // An unnormalized normal gets rescaled, which is what the frustum
    // extraction relies on.
    CHECK_NEARLY_EQ(normalize(Plane{ { 0, 4, 0 }, 8.0f }).normal, axis::up, 1e-5f);
    CHECK_NEAR(normalize(Plane{ { 0, 4, 0 }, 8.0f }).distance, 2.0f, 1e-5);
}

D1_TEST(shape_plane_from_three_points_winds_counter_clockwise) {
    // Counter-clockwise seen from the front, matching OpenGL's default
    // front-facing winding and glTF's.
    const Plane p = plane_from_points({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, -1 });
    CHECK_NEARLY_EQ(p.normal, axis::up, 1e-5f);
}

D1_TEST(shape_degenerate_plane_lets_everything_through) {
    // This is what the far plane of an infinite frustum becomes, and a culling
    // loop has to be able to test it without a special case.
    CHECK(is_degenerate(plane_everything_inside));
    CHECK_GT(signed_distance(plane_everything_inside, Vec3{ 0, 0, 0 }), 0.0f);
    CHECK_GT(signed_distance(plane_everything_inside, Vec3{ 1e9f, -1e9f, 1e9f }), 0.0f);
    CHECK(!is_degenerate(plane_from_point_normal({ 0, 0, 0 }, axis::up)));
}

D1_TEST(shape_obb) {
    const OBB turned{ { 0, 0, 0 }, { 1, 1, 1 }, quat_from_axis_y(radians(45.0f)) };

    CHECK(contains(turned, Vec3{}));
    // Along its own axes it still reaches 1; along the world axes it now
    // reaches further, because the corner has swung round.
    CHECK(contains(turned, Vec3{ 1.4f, 0, 0 }));
    CHECK(!contains(turned, Vec3{ 1.5f, 0, 0 }));

    CHECK_NEARLY_EQ(to_obb_space(turned, from_obb_space(turned, Vec3{ 0.3f, -0.2f, 0.7f })),
                    (Vec3{ 0.3f, -0.2f, 0.7f }), 1e-5f);

    const auto axes = axes_of(turned);
    CHECK_NEAR(dot(axes[0], axes[1]), 0.0f, 1e-5);
    CHECK_NEAR(dot(axes[1], axes[2]), 0.0f, 1e-5);
    CHECK_NEAR(length(axes[0]), 1.0f, 1e-5);

    // An unrotated OBB is exactly the box it came from.
    const AABB box{ { -1, -2, -3 }, { 4, 5, 6 } };
    const OBB plain = obb_from_aabb(box);
    CHECK_EQ(plain.rotation, quat_identity);
    CHECK_NEARLY_EQ(aabb_from_obb(plain).min, box.min, 1e-4f);
    CHECK_NEARLY_EQ(aabb_from_obb(plain).max, box.max, 1e-4f);

    // Fitting an AABB around a rotated box makes it bigger — the reason OBBs
    // exist at all.
    CHECK_GT(volume(aabb_from_obb(turned)), volume(AABB{ { -1, -1, -1 }, { 1, 1, 1 } }));
}

D1_TEST(shape_capsule) {
    const Capsule c = capsule_standing({ 0, 0, 0 }, 2.0f, 0.5f);
    // A 2 m capsule with 0.5 m caps has a 1 m straight section between them.
    CHECK_NEARLY_EQ(c.a, (Vec3{ 0, 0.5f, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(c.b, (Vec3{ 0, 1.5f, 0 }), 1e-5f);
    CHECK_NEAR(c.radius, 0.5f, 1e-6);

    // Its bounds are exactly the requested height.
    const AABB bounds = aabb_from_capsule(c);
    CHECK_NEAR(bounds.min.y, 0.0f, 1e-5);
    CHECK_NEAR(bounds.max.y, 2.0f, 1e-5);

    // Asking for a capsule shorter than its own caps collapses to a sphere
    // rather than turning inside out.
    const Capsule squat = capsule_standing({ 0, 0, 0 }, 0.5f, 1.0f);
    CHECK_EQ(squat.a, squat.b);
}

D1_TEST(shape_triangle) {
    const Triangle t{ { 0, 0, 0 }, { 2, 0, 0 }, { 0, 2, 0 } };

    CHECK_NEARLY_EQ(normal_of(t), (Vec3{ 0, 0, 1 }), 1e-5f);  // counter-clockwise from +Z
    CHECK_NEAR(area(t), 2.0f, 1e-5);
    CHECK_NEARLY_EQ(centroid(t), (Vec3{ 2.0f / 3.0f, 2.0f / 3.0f, 0 }), 1e-5f);
    CHECK_EQ(aabb_from_triangle(t), (AABB{ { 0, 0, 0 }, { 2, 2, 0 } }));
    CHECK_NEARLY_EQ(plane_of(t).normal, (Vec3{ 0, 0, 1 }), 1e-5f);
}

D1_TEST(shape_barycentric_weights_mix_the_corners_back) {
    const Triangle t{ { 0, 0, 0 }, { 2, 0, 0 }, { 0, 2, 0 } };

    CHECK_NEARLY_EQ(barycentric(t, t.a), (Vec3{ 1, 0, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(barycentric(t, t.b), (Vec3{ 0, 1, 0 }), 1e-5f);
    CHECK_NEARLY_EQ(barycentric(t, t.c), (Vec3{ 0, 0, 1 }), 1e-5f);
    CHECK_NEARLY_EQ(barycentric(t, centroid(t)), splat3(1.0f / 3.0f), 1e-5f);

    // The weights always sum to 1, and mixing the corners by them gives the
    // point back — which is exactly how a raycast turns a hit into a texture
    // coordinate.
    for (Vec3 p : { Vec3{ 0.3f, 0.4f, 0 }, Vec3{ 1.5f, 0.2f, 0 }, Vec3{ -1, 3, 0 } }) {
        const Vec3 w = barycentric(t, p);
        CHECK_NEAR(w.x + w.y + w.z, 1.0f, 1e-4);
        CHECK_NEARLY_EQ(t.a * w.x + t.b * w.y + t.c * w.z, p, 1e-4f);
    }

    // Outside the triangle, at least one weight goes negative — which is how
    // an inside test is written.
    const Vec3 outside = barycentric(t, Vec3{ 3, 3, 0 });
    CHECK_LT(min_component(outside), 0.0f);
}
