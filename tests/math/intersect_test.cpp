// tests/math/intersect_test.cpp
//
// Raycasts and overlap tests. The raycasts are checked two ways: against
// hand-worked answers where the geometry is simple enough to do in your head,
// and against the shape's own distance function over thousands of random rays,
// because a hit point that is not actually on the shape is the failure that
// hand-picked cases miss.

#include "d1/core/random.h"
#include "d1/math/intersect.h"
#include "tests/test.h"

using namespace d1;

namespace {
const Plane    ground{ axis::up, 0.0f };
const Sphere   ball{ { 0, 0, 0 }, 1.0f };
const AABB     box{ { -1, -1, -1 }, { 1, 1, 1 } };
const Triangle tri{ { 0, 0, 0 }, { 2, 0, 0 }, { 0, 2, 0 } };
const Capsule  cap{ { 0, -1, 0 }, { 0, 1, 0 }, 0.5f };
}  // namespace

D1_TEST(raycast_a_miss_returns_a_harmless_result) {
    // Everything zero, so code that forgets to check `hit` gets a result at the
    // origin rather than whatever the last call left behind.
    const RayHit miss = raycast(Ray{ { 0, 5, 0 }, axis::up }, ground);
    CHECK(!miss.hit);
    CHECK(!miss);  // the explicit bool conversion
    CHECK_EQ(miss.distance, 0.0f);
    CHECK_EQ(miss.point, (Vec3{}));
    CHECK_EQ(miss.normal, (Vec3{}));
}

D1_TEST(raycast_plane) {
    const RayHit hit = raycast(Ray{ { 0, 5, 0 }, axis::down }, ground);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 5.0f, 1e-5);
    CHECK_NEARLY_EQ(hit.point, (Vec3{}), 1e-5f);
    CHECK_NEARLY_EQ(hit.normal, axis::up, 1e-5f);

    // The normal always faces back toward the ray, whichever side it came from.
    CHECK_NEARLY_EQ(raycast(Ray{ { 0, -5, 0 }, axis::up }, ground).normal, axis::down, 1e-5f);

    CHECK(!raycast(Ray{ { 0, 5, 0 }, axis::up }, ground).hit);      // pointing away
    CHECK(!raycast(Ray{ { 0, 5, 0 }, axis::right }, ground).hit);   // parallel
}

D1_TEST(raycast_sphere) {
    const RayHit hit = raycast(Ray{ { 0, 0, 5 }, axis::forward }, ball);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 4.0f, 1e-4);     // the near surface, not the centre
    CHECK_NEARLY_EQ(hit.normal, (Vec3{ 0, 0, 1 }), 1e-4f);

    CHECK(!raycast(Ray{ { 0, 2, 5 }, axis::forward }, ball).hit);       // past the side
    CHECK(raycast(Ray{ { 0, 0.999f, 5 }, axis::forward }, ball).hit);   // grazing
    CHECK(!raycast(Ray{ { 0, 0, -5 }, axis::forward }, ball).hit);      // entirely behind

    // Starting inside is a hit at distance 0 — the ray is already touching.
    const RayHit inside = raycast(Ray{ { 0, 0, 0 }, axis::forward }, ball);
    CHECK(inside.hit);
    CHECK_EQ(inside.distance, 0.0f);
}

D1_TEST(raycast_aabb) {
    RayHit hit = raycast(Ray{ { 0, 0, 5 }, axis::forward }, box);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 4.0f, 1e-4);
    CHECK_NEARLY_EQ(hit.normal, (Vec3{ 0, 0, 1 }), 1e-5f);

    hit = raycast(Ray{ { -5, 0, 0 }, axis::right }, box);
    REQUIRE(hit.hit);
    CHECK_NEARLY_EQ(hit.normal, (Vec3{ -1, 0, 0 }), 1e-5f);  // the face it entered

    CHECK(!raycast(Ray{ { 0, 3, 5 }, axis::forward }, box).hit);
    CHECK(!raycast(Ray{ { 0, 0, -5 }, axis::forward }, box).hit);

    // A ray exactly parallel to a pair of faces is the divide-by-zero case.
    CHECK(!raycast(Ray{ { 0, 5, 0 }, axis::right }, box).hit);  // outside that slab
    CHECK(raycast(Ray{ { -5, 0, 0 }, axis::right }, box).hit);  // inside it

    const RayHit inside = raycast(Ray{ { 0, 0, 0 }, axis::forward }, box);
    CHECK(inside.hit);
    CHECK_EQ(inside.distance, 0.0f);
}

D1_TEST(raycast_aabb_hit_points_are_on_the_box) {
    // The check hand-written cases cannot make: whatever it reports, the point
    // must be on the surface, and must be the point the distance names.
    Random rng(7);
    for (int i = 0; i < 2000; ++i) {
        const Vec3 origin{ rng.range(-4, 4), rng.range(-4, 4), rng.range(-4, 4) };
        const Vec3 target{ rng.range(-2, 2), rng.range(-2, 2), rng.range(-2, 2) };
        if (length_squared(target - origin) < 0.01f) continue;

        const Ray ray = ray_from_points(origin, target);
        const RayHit hit = raycast(ray, box);
        if (!hit.hit || hit.distance == 0.0f) continue;

        CHECK_LE(distance_to(box, hit.point), 1e-3f);
        CHECK_NEARLY_EQ(hit.point, ray_at(ray, hit.distance), 1e-3f);
        CHECK_LE(dot(hit.normal, ray.direction), 1e-4f);  // faces back at the ray
    }
}

D1_TEST(raycast_triangle) {
    RayHit hit = raycast(Ray{ { 0.5f, 0.5f, 3 }, axis::forward }, tri);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 3.0f, 1e-4);
    CHECK_NEARLY_EQ(hit.normal, (Vec3{ 0, 0, 1 }), 1e-4f);

    CHECK(!raycast(Ray{ { 1.5f, 1.5f, 3 }, axis::forward }, tri).hit);   // past the long edge
    CHECK(!raycast(Ray{ { -0.1f, -0.1f, 3 }, axis::forward }, tri).hit); // outside a corner
    CHECK(!raycast(Ray{ { 0.5f, 0.5f, 0 }, axis::right }, tri).hit);     // in its plane

    // Double sided, with the normal flipped to face the ray.
    hit = raycast(Ray{ { 0.5f, 0.5f, -3 }, axis::back }, tri);
    REQUIRE(hit.hit);
    CHECK_NEARLY_EQ(hit.normal, (Vec3{ 0, 0, -1 }), 1e-4f);
}

D1_TEST(raycast_obb) {
    // Turned 45 degrees, the near corner now points at the camera, so the ray
    // meets it sqrt(2) sooner than it would meet a flat face.
    const OBB turned{ { 0, 0, 0 }, { 1, 1, 1 }, quat_from_axis_y(radians(45.0f)) };
    const RayHit hit = raycast(Ray{ { 0, 0, 5 }, axis::forward }, turned);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 5.0f - std::sqrt(2.0f), 1e-3);

    // With no rotation it must agree with the AABB test exactly.
    const OBB plain = obb_from_aabb(box);
    for (Vec3 from : { Vec3{ 0, 0, 5 }, Vec3{ -5, 0.3f, 0 }, Vec3{ 2, 4, 3 } }) {
        const Ray ray = ray_from_points(from, Vec3{ 0, 0, 0 });
        const RayHit a = raycast(ray, plain);
        const RayHit b = raycast(ray, box);
        CHECK_EQ(a.hit, b.hit);
        if (a.hit && b.hit) {
            CHECK_NEAR(a.distance, b.distance, 1e-4);
            CHECK_NEARLY_EQ(a.normal, b.normal, 1e-4f);
        }
    }
}

D1_TEST(raycast_capsule) {
    RayHit hit = raycast(Ray{ { 5, 0, 0 }, axis::left }, cap);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 4.5f, 1e-4);                  // the curved side
    CHECK_NEARLY_EQ(hit.normal, axis::right, 1e-4f);

    hit = raycast(Ray{ { 0, 5, 0 }, axis::down }, cap);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 3.5f, 1e-4);                  // the top cap
    CHECK_NEARLY_EQ(hit.normal, axis::up, 1e-4f);

    CHECK(!raycast(Ray{ { 5, 2.0f, 0 }, axis::left }, cap).hit);  // above the cap
    CHECK(raycast(Ray{ { 5, 1.4f, 0 }, axis::left }, cap).hit);   // just inside it

    // A capsule with no length between its ends is a sphere.
    const RayHit degenerate = raycast(Ray{ { 0, 0, 5 }, axis::forward },
                                      Capsule{ { 0, 0, 0 }, { 0, 0, 0 }, 1.0f });
    CHECK(degenerate.hit);
    CHECK_NEAR(degenerate.distance, 4.0f, 1e-4);
}

D1_TEST(raycast_capsule_hit_points_are_on_the_capsule) {
    // Three surfaces stitched together — the tube and two caps — so the seams
    // are where this would go wrong.
    Random rng(31);
    for (int i = 0; i < 2000; ++i) {
        const Vec3 origin{ rng.range(-4, 4), rng.range(-4, 4), rng.range(-4, 4) };
        const Vec3 target{ rng.range(-2, 2), rng.range(-2, 2), rng.range(-2, 2) };
        if (length_squared(target - origin) < 0.01f) continue;

        const Ray ray = ray_from_points(origin, target);
        const RayHit hit = raycast(ray, cap);
        if (!hit.hit || hit.distance == 0.0f) continue;

        CHECK_LE(distance_to(cap, hit.point), 1e-3f);
        CHECK_NEARLY_EQ(hit.point, ray_at(ray, hit.distance), 1e-3f);
        CHECK_NEAR(length(hit.normal), 1.0f, 1e-3);
    }
}

D1_TEST(raycast_capsule_reports_the_nearest_of_the_three_surfaces) {
    // A ray along the axis has to hit the near cap, not the far one and not
    // the tube — the case where taking the first solution found goes wrong.
    const RayHit hit = raycast(Ray{ { 0, 5, 0 }, axis::down }, cap);
    REQUIRE(hit.hit);
    CHECK_NEAR(hit.distance, 3.5f, 1e-4);  // not 6.5, which is the far cap
}

D1_TEST(overlaps_aabb) {
    CHECK(overlaps(box, AABB{ { 0.5f, 0.5f, 0.5f }, { 2, 2, 2 } }));
    CHECK(overlaps(box, AABB{ { 1, 0, 0 }, { 2, 1, 1 } }));  // touching counts
    CHECK(!overlaps(box, AABB{ { 1.5f, 0, 0 }, { 2, 1, 1 } }));
    CHECK(overlaps(box, box));
    // Separated on one axis only is still separated.
    CHECK(!overlaps(box, AABB{ { -1, -1, 5 }, { 1, 1, 6 } }));
}

D1_TEST(overlaps_sphere) {
    CHECK(overlaps(ball, Sphere{ { 1.5f, 0, 0 }, 1.0f }));
    CHECK(overlaps(ball, Sphere{ { 2.0f, 0, 0 }, 1.0f }));  // exactly touching
    CHECK(!overlaps(ball, Sphere{ { 2.5f, 0, 0 }, 1.0f }));
    CHECK(overlaps(ball, Sphere{ { 0, 0, 0 }, 0.1f }));     // one inside the other
}

D1_TEST(overlaps_mixed_shapes) {
    CHECK(overlaps(box, Sphere{ { 1.4f, 0, 0 }, 0.5f }));
    CHECK(!overlaps(box, Sphere{ { 1.6f, 0, 0 }, 0.5f }));
    CHECK(overlaps(Sphere{ { 1.4f, 0, 0 }, 0.5f }, box));   // either order
    CHECK(overlaps(box, Sphere{ { 0, 0, 0 }, 0.1f }));      // sphere inside the box

    // A sphere near a box corner: the naive per-axis test says yes here, and
    // it is wrong, because the corner is further away than any single face.
    CHECK(!overlaps(box, Sphere{ { 1.5f, 1.5f, 1.5f }, 0.8f }));
    CHECK(overlaps(box, Sphere{ { 1.5f, 1.5f, 1.5f }, 0.9f }));

    CHECK(overlaps(cap, Sphere{ { 0.9f, 0, 0 }, 0.5f }));
    CHECK(!overlaps(cap, Sphere{ { 1.1f, 0, 0 }, 0.5f }));
    CHECK(overlaps(cap, Capsule{ { -2, 0, 0 }, { 2, 0, 0 }, 0.4f }));   // crossing
    CHECK(!overlaps(cap, Capsule{ { 3, -1, 0 }, { 3, 1, 0 }, 0.4f }));  // parallel, apart

    CHECK(overlaps(tri, Sphere{ { 0.5f, 0.5f, 0.4f }, 0.5f }));
    CHECK(!overlaps(tri, Sphere{ { 0.5f, 0.5f, 1.0f }, 0.4f }));

    const OBB turned{ { 0, 0, 0 }, { 1, 1, 1 }, quat_from_axis_y(radians(45.0f)) };
    CHECK(overlaps(turned, Sphere{ { 1.5f, 0, 0 }, 0.3f }));   // reaches the swung corner
    CHECK(!overlaps(turned, Sphere{ { 1.5f, 0, 0 }, 0.05f }));
}

D1_TEST(overlaps_agrees_with_the_distance_functions) {
    // Two independent routes to the same answer, over enough cases to catch a
    // boundary that is off by a radius somewhere.
    Random rng(555);
    for (int i = 0; i < 4000; ++i) {
        const Sphere s{ { rng.range(-3, 3), rng.range(-3, 3), rng.range(-3, 3) },
                        rng.range(0.05f, 1.5f) };

        CHECK_EQ(overlaps(box, s), distance_to(box, s.center) <= s.radius);
        CHECK_EQ(overlaps(tri, s), distance_to(tri, s.center) <= s.radius);
        CHECK_EQ(overlaps(cap, s), distance_to(cap, s.center) <= s.radius);
    }
}

D1_TEST(side_of_a_plane) {
    CHECK_EQ(side_of(ground, Sphere{ { 0, 5, 0 }, 1.0f }), 1);
    CHECK_EQ(side_of(ground, Sphere{ { 0, -5, 0 }, 1.0f }), -1);
    CHECK_EQ(side_of(ground, Sphere{ { 0, 0.5f, 0 }, 1.0f }), 0);
    CHECK(overlaps(ground, Sphere{ { 0, 0.5f, 0 }, 1.0f }));

    CHECK_EQ(side_of(ground, AABB{ { -1, 2, -1 }, { 1, 4, 1 } }), 1);
    CHECK_EQ(side_of(ground, AABB{ { -1, -4, -1 }, { 1, -2, 1 } }), -1);
    CHECK_EQ(side_of(ground, box), 0);

    // A tilted plane against a box is where the absolute-normal trick earns
    // its keep: the box's reach along the normal is not any single half-extent.
    const Plane tilted = plane_from_point_normal({ 0, 0, 0 }, normalize(Vec3{ 1, 1, 0 }));
    CHECK_EQ(side_of(tilted, AABB{ { 2, 2, -1 }, { 3, 3, 1 } }), 1);
    CHECK_EQ(side_of(tilted, box), 0);
}

// ---------------------------------------------------------------- culling

namespace {
// The independent answer, used to check the frustum planes: a point is visible
// exactly when the projection lands it inside the clip box. This shares no code
// with the plane extraction.
bool visible_by_projection(const Mat4& view_projection, Vec3 p) {
    const Vec4 clip = view_projection * vec4(p, 1.0f);
    if (clip.w <= 0.0f) return false;  // behind the camera
    const Vec3 ndc = xyz(clip) / clip.w;
    return ndc.x >= -1.0f && ndc.x <= 1.0f && ndc.y >= -1.0f && ndc.y <= 1.0f &&
           ndc.z >= 0.0f && ndc.z <= 1.0f;
}

const Mat4 view = look_at({ 0, 3, 10 }, { 0, 0, 0 });
const Mat4 view_projection = perspective(radians(55.0f), 16.0f / 9.0f, 0.25f) * view;
}  // namespace

D1_TEST(frustum_extraction_from_a_reversed_z_projection) {
    const Frustum f = frustum_from_matrix(view_projection);

    // With an infinite far plane there is no far plane to extract, and the
    // slot holds a plane everything is in front of so a culling loop can still
    // test all six without a special case.
    CHECK(is_degenerate(f.planes[frustum::far_plane]));

    for (int i = 0; i < frustum::count; ++i) {
        if (i == frustum::far_plane) continue;
        CHECK(!is_degenerate(f.planes[i]));
        CHECK_NEAR(length(f.planes[i].normal), 1.0f, 1e-4);
    }

    CHECK(contains(f, Vec3{ 0, 0, 0 }));
    CHECK(!contains(f, Vec3{ 0, 3, 20 }));            // behind the camera
    CHECK(!contains(f, Vec3{ 100, 0, 0 }));           // off to the side
    CHECK(contains(f, Vec3{ 0, 2.9f, -1.0e6f }));     // a thousand km away, still visible
}

D1_TEST(frustum_contains_matches_the_projection_exactly) {
    const Frustum f = frustum_from_matrix(view_projection);

    Random rng(12345);
    int inside = 0;
    for (int i = 0; i < 20000; ++i) {
        const Vec3 p{ rng.range(-40, 40), rng.range(-40, 40), rng.range(-40, 40) };
        const bool by_planes = contains(f, p);
        CHECK_EQ(by_planes, visible_by_projection(view_projection, p));
        if (by_planes) ++inside;
    }
    // Guards against the test passing because everything is inside, or nothing.
    CHECK_GT(inside, 500);
    CHECK_LT(inside, 19000);
}

D1_TEST(frustum_culling_never_hides_something_visible) {
    // The frustum test is allowed to keep things that turn out to be off
    // screen — that costs one wasted draw. It is never allowed to throw away
    // something visible, which would be a hole in the picture.
    const Frustum f = frustum_from_matrix(view_projection);

    Random rng(888);
    for (int i = 0; i < 4000; ++i) {
        const Vec3 c{ rng.range(-40, 40), rng.range(-40, 40), rng.range(-40, 40) };
        const Vec3 h{ rng.range(0.1f, 3.0f), rng.range(0.1f, 3.0f), rng.range(0.1f, 3.0f) };
        const AABB b{ c - h, c + h };

        if (!overlaps(f, b)) {
            // Culled, so nothing about it may be visible.
            CHECK(!visible_by_projection(view_projection, c));
            for (Vec3 corner : corners(b)) CHECK(!visible_by_projection(view_projection, corner));
        }

        const Sphere s{ c, h.x };
        if (!overlaps(f, s)) CHECK(!visible_by_projection(view_projection, c));
    }
}

D1_TEST(frustum_from_an_orthographic_projection) {
    // An ortho projection has two real depth planes rather than one, and the
    // documented consequence is that they land in the array the other way
    // round. Culling is unaffected, because all six get tested either way.
    const Mat4 ortho_vp = ortho(-10, 10, -6, 6, 1.0f, 50.0f) * view;
    const Frustum f = frustum_from_matrix(ortho_vp);

    for (const Plane& plane : f.planes) CHECK(!is_degenerate(plane));

    Random rng(246);
    for (int i = 0; i < 20000; ++i) {
        const Vec3 p{ rng.range(-40, 40), rng.range(-40, 40), rng.range(-40, 40) };
        CHECK_EQ(contains(f, p), visible_by_projection(ortho_vp, p));
    }
}
