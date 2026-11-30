// tests/gfx/camera_test.cpp
//
// A camera is all right answers, so nearly all of it is testable without a
// window. What is checked here is what a scratchpad program proved first, by a
// second route each time — the depth convention against the algebra, the field
// of view against trigonometry, the unprojection against a hand-derived
// inverse, and the frustum against the definition of the clip box it comes
// from. Writing these from the implementation instead would only have recorded
// what the code does.
//
// The failures worth catching here are the quiet ones. A camera whose
// orthographic mode is not reversed-Z renders inside out. A world_to_screen
// that forgets to check w puts markers for things behind the player in the
// middle of the screen. A cached matrix that is not rebuilt shows the previous
// frame. None of the three produces an error message.

#include "d1/gfx/camera.h"
#include "d1/core/random.h"
#include "d1/math/intersect.h"
#include "d1/math/mat.h"
#include "d1/math/scalar.h"
#include "d1/math/shapes.h"
#include "tests/test.h"

#include <cmath>
#include <limits>

using d1::gfx::Camera;
using d1::gfx::Projection;

namespace {

// A camera that is not looking along an axis and not sitting at the origin, so
// that a dropped rotation or a sign error cannot pass by symmetry.
Camera awkward_camera() {
    Camera camera;
    camera.set_viewport(1280, 720);
    camera.set_perspective(d1::radians(60.0f), 0.1f);
    camera.set_position({ 3.0f, 4.0f, 5.0f });
    camera.look_at({ -2.0f, 1.0f, -6.0f });
    return camera;
}

}  // namespace

// ------------------------------------------------------------ the convention

D1_TEST(perspective_depth_is_reversed_and_has_no_far_plane) {
    Camera camera = awkward_camera();
    camera.set_position(d1::axis::zero);
    camera.set_orientation(d1::quat_identity);  // looking down -Z

    // Reversed-Z: the near plane is depth 1 and distance falls toward 0. The
    // whole engine's depth setup — GL_GREATER, clear to 0 — assumes this.
    d1::Vec3 screen;
    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -0.1f }, screen));
    CHECK_NEAR(screen.z, 1.0, 1e-5);

    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -1.0f }, screen));
    CHECK_NEAR(screen.z, 0.1, 1e-5);   // near / distance

    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -1000.0f }, screen));
    CHECK_NEAR(screen.z, 0.0001, 1e-6);

    // 200,000 km away and still in front of the far plane, because there isn't
    // one. This is what the infinite projection buys and what a game drawing a
    // planet from orbit depends on.
    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -2.0e8f }, screen));
    CHECK_GT(screen.z, 0.0f);

    CHECK(camera.far_plane() == std::numeric_limits<float>::infinity());
}

D1_TEST(orthographic_depth_is_reversed_too) {
    // The one that would break silently. mat.h's ortho() maps its `near`
    // argument to depth 0, so Camera hands it near and far swapped. Undo that
    // and the scene renders inside out, with no GL error and nothing in the
    // code looking wrong.
    Camera camera;
    camera.set_viewport(800, 600);
    camera.set_orthographic(5.0f, 1.0f, 101.0f);

    d1::Vec3 screen;
    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -1.0f }, screen));
    CHECK_NEAR(screen.z, 1.0, 1e-5);        // near plane is 1

    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -101.0f }, screen));
    CHECK_NEAR(screen.z, 0.0, 1e-5);        // far plane is 0

    REQUIRE(camera.world_to_screen({ 0.0f, 0.0f, -51.0f }, screen));
    CHECK_NEAR(screen.z, 0.5, 1e-5);        // and it is linear in between

    CHECK_NEAR(camera.far_plane(), 101.0, 1e-6);
}

D1_TEST(orthographic_does_not_shrink_things_with_distance) {
    Camera camera;
    camera.set_viewport(800, 800);          // square, so half_width == half_height
    camera.set_orthographic(5.0f, 0.1f, 100.0f);

    // The same offset from the axis lands on the same pixel whatever the depth.
    d1::Vec3 near_point, far_point;
    REQUIRE(camera.world_to_screen({ 2.5f, 0.0f, -5.0f }, near_point));
    REQUIRE(camera.world_to_screen({ 2.5f, 0.0f, -50.0f }, far_point));
    CHECK_NEAR(near_point.x, far_point.x, 1e-3);

    // And half_height means exactly what it says: 5 units up is the top edge.
    d1::Vec3 top;
    REQUIRE(camera.world_to_screen({ 0.0f, 5.0f, -20.0f }, top));
    CHECK_NEAR(top.y, 0.0, 1e-3);
}

// -------------------------------------------------------- the lens, by angles

D1_TEST(field_of_view_matches_the_trigonometry) {
    Camera camera;
    camera.set_viewport(1280, 720);
    camera.set_perspective(d1::radians(60.0f), 0.1f);

    const float distance = 7.0f;
    const float half_h   = std::tan(d1::radians(60.0f) * 0.5f) * distance;
    const float half_w   = half_h * camera.aspect();

    // A point exactly on the top edge of the view lands on the top row of
    // pixels; one on the right edge lands on the last column.
    d1::Vec3 top, right;
    REQUIRE(camera.world_to_screen({ 0.0f, half_h, -distance }, top));
    REQUIRE(camera.world_to_screen({ half_w, 0.0f, -distance }, right));

    CHECK_NEAR(top.y, 0.0, 1e-2);
    CHECK_NEAR(right.x, 1280.0, 1e-2);
}

D1_TEST(resizing_the_window_keeps_the_vertical_view_and_widens_the_horizontal) {
    Camera camera;
    camera.set_perspective(d1::radians(60.0f), 0.1f);
    camera.set_viewport(1000, 1000);

    const d1::Vec3 up_edge{ 0.0f, std::tan(d1::radians(30.0f)) * 10.0f, -10.0f };

    d1::Vec3 square;
    REQUIRE(camera.world_to_screen(up_edge, square));
    CHECK_NEAR(square.y, 0.0, 1e-2);        // on the top edge

    camera.set_viewport(2000, 1000);        // twice as wide
    d1::Vec3 wide;
    REQUIRE(camera.world_to_screen(up_edge, wide));
    CHECK_NEAR(wide.y, 0.0, 1e-2);          // still exactly on the top edge

    // The vertical field of view is the one held fixed, so a wider window shows
    // more of the world to the sides rather than stretching what was there.
    CHECK_NEAR(camera.aspect(), 2.0, 1e-6);
}

D1_TEST(a_zero_sized_viewport_does_not_produce_nonsense) {
    // A minimised window reports a height of zero. That is a normal thing for a
    // window to do and a division by zero for the aspect ratio.
    Camera camera;
    camera.set_viewport(0, 0);

    CHECK_EQ(camera.viewport_width(), 1);
    CHECK_EQ(camera.viewport_height(), 1);
    CHECK(std::isfinite(camera.aspect()));
    CHECK(std::isfinite(camera.view_projection()[0].x));
}

// ------------------------------------------------------------ where it points

D1_TEST(the_camera_axes_are_orthonormal_and_forward_is_minus_z) {
    Camera camera;
    CHECK_NEARLY_EQ(camera.forward(), d1::axis::forward, 1e-6f);
    CHECK_NEARLY_EQ(camera.right(), d1::axis::right, 1e-6f);
    CHECK_NEARLY_EQ(camera.up(), d1::axis::up, 1e-6f);

    Camera awkward = awkward_camera();
    CHECK_NEAR(d1::length(awkward.forward()), 1.0, 1e-5);
    CHECK_NEAR(d1::dot(awkward.forward(), awkward.right()), 0.0, 1e-5);
    CHECK_NEAR(d1::dot(awkward.forward(), awkward.up()), 0.0, 1e-5);
    CHECK_NEAR(d1::dot(awkward.right(), awkward.up()), 0.0, 1e-5);
}

D1_TEST(look_at_points_forward_at_the_target) {
    Camera camera;
    camera.set_position({ 3.0f, 4.0f, 5.0f });
    camera.look_at({ -2.0f, 1.0f, -6.0f });

    const d1::Vec3 expected = d1::normalize(d1::Vec3{ -2.0f, 1.0f, -6.0f } -
                                            d1::Vec3{ 3.0f, 4.0f, 5.0f });
    CHECK_NEARLY_EQ(camera.forward(), expected, 1e-5f);

    // And the target is dead centre of the screen, which is the same claim
    // arrived at through the matrices rather than the vectors.
    d1::Vec3 screen;
    REQUIRE(camera.world_to_screen({ -2.0f, 1.0f, -6.0f }, screen));
    CHECK_NEAR(screen.x, 640.0, 1e-2);
    CHECK_NEAR(screen.y, 360.0, 1e-2);
}

D1_TEST(looking_straight_down_does_not_degenerate) {
    // `up` is a hint, not a guarantee: pointed straight along it there is no
    // unique right vector and the naive cross product is zero, which spreads
    // NaN through the view matrix and blanks the screen. The claim in the docs
    // is that it stays usable, so check that rather than assuming it.
    Camera camera;
    camera.set_position({ 0.0f, 10.0f, 0.0f });
    camera.look_at(d1::axis::zero);   // straight down, exactly along -up

    CHECK_NEARLY_EQ(camera.forward(), d1::axis::down, 1e-4f);
    CHECK_NEAR(d1::length(camera.right()), 1.0, 1e-4);
    CHECK_NEAR(d1::dot(camera.forward(), camera.right()), 0.0, 1e-4);
    CHECK_NEAR(d1::dot(camera.right(), camera.up()), 0.0, 1e-4);
    CHECK(std::isfinite(camera.view_projection()[0].x));

    // Straight up too, which is the other way to hit the same degeneracy.
    camera.look_at({ 0.0f, 20.0f, 0.0f });
    CHECK_NEARLY_EQ(camera.forward(), d1::axis::up, 1e-4f);
    CHECK_NEAR(d1::length(camera.right()), 1.0, 1e-4);
    CHECK(std::isfinite(camera.view_projection()[0].x));
}

D1_TEST(an_unnormalized_orientation_is_normalized_on_the_way_in) {
    // A quaternion accumulated frame by frame drifts off unit length, and a
    // view matrix built from a long one scales the whole world. Taking the
    // normalize() here means no caller has to remember.
    Camera camera;
    const d1::Quat drifted = d1::quat_from_axis_y(d1::radians(35.0f)) * 1.4f;
    camera.set_orientation(drifted);

    CHECK_NEAR(d1::length(camera.orientation()), 1.0, 1e-5);
    CHECK_NEAR(d1::length(camera.forward()), 1.0, 1e-5);
    CHECK_NEAR(d1::length(camera.right()), 1.0, 1e-5);

    Camera reference;
    reference.set_orientation(d1::quat_from_axis_y(d1::radians(35.0f)));
    CHECK(d1::nearly_equal(camera.view(), reference.view(), 1e-4f));
}

D1_TEST(the_view_matrix_keeps_roll) {
    // Building the view with look_at(position, position + forward) would throw
    // roll away, and nothing would look wrong until a cockpit or a shaking
    // camera refused to tilt. Rolling about the view axis must move `right`.
    Camera camera;
    camera.set_orientation(d1::quat_from_axis_angle(d1::axis::forward, d1::radians(90.0f)));

    // A positive turn about the view axis, which is -Z rather than +Z, takes
    // `right` down rather than up. Worth having written down: the sign of a
    // roll is the kind of thing that gets guessed wrong twice.
    CHECK_NEARLY_EQ(camera.forward(), d1::axis::forward, 1e-5f);
    CHECK_NEARLY_EQ(camera.right(), d1::axis::down, 1e-5f);
    CHECK_NEARLY_EQ(camera.up(), d1::axis::right, 1e-5f);

    // A point above the camera now appears to the side of the screen.
    d1::Vec3 screen;
    REQUIRE(camera.world_to_screen({ 0.0f, 1.0f, -10.0f }, screen));
    CHECK_NEAR(screen.y, 360.0, 1e-2);                          // no longer above centre
    CHECK_LT(screen.x, 640.0f);
}

// ------------------------------------------------------------ screen to world

D1_TEST(world_to_screen_and_back_returns_the_same_point) {
    Camera camera = awkward_camera();
    d1::Random rng(4242);

    for (int i = 0; i < 500; ++i) {
        const d1::Vec3 world{ rng.range(-40.0f, 40.0f), rng.range(-40.0f, 40.0f),
                              rng.range(-40.0f, 40.0f) };

        d1::Vec3 screen;
        if (!camera.world_to_screen(world, screen)) continue;   // behind the camera

        const d1::Vec3 back = camera.screen_to_world({ screen.x, screen.y }, screen.z);
        CHECK_NEARLY_EQ(back, world, 5e-2f);
    }
}

D1_TEST(a_point_behind_the_camera_is_rejected_rather_than_mirrored) {
    Camera camera = awkward_camera();

    const d1::Vec3 behind = camera.position() - camera.forward() * 10.0f;

    d1::Vec3 screen{ -1.0f, -1.0f, -1.0f };
    CHECK(!camera.world_to_screen(behind, screen));

    // Untouched on failure, so a caller that ignores the return value at least
    // does not get a plausible-looking position.
    CHECK_NEAR(screen.x, -1.0, 1e-6);

    // The trap this guards: the perspective divide by a negative w would put
    // that point comfortably inside the screen, mirrored through the centre.
    const d1::Vec4 clip = camera.view_projection() *
                          d1::Vec4{ behind.x, behind.y, behind.z, 1.0f };
    REQUIRE(clip.w < 0.0f);
    const d1::Vec3 ndc = d1::xyz(clip) * (1.0f / clip.w);
    CHECK(ndc.x > -1.0f && ndc.x < 1.0f);
    CHECK(ndc.y > -1.0f && ndc.y < 1.0f);
}

D1_TEST(screen_to_world_at_depth_one_lands_on_the_near_plane) {
    Camera camera = awkward_camera();

    for (d1::Vec2 pixel : { d1::Vec2{ 640.0f, 360.0f }, d1::Vec2{ 0.0f, 0.0f },
                            d1::Vec2{ 1280.0f, 720.0f }, d1::Vec2{ 200.0f, 600.0f } }) {
        const d1::Vec3 point = camera.screen_to_world(pixel, 1.0f);
        // Distance measured along the view direction, which is what "on the
        // near plane" means — not distance from the eye, which is larger at
        // the corners.
        CHECK_NEAR(d1::dot(point - camera.position(), camera.forward()),
                   camera.near_plane(), 1e-4);
    }
}

D1_TEST(unprojecting_the_point_at_infinity_does_not_divide_by_zero) {
    // Depth 0 is infinitely far away under an infinite far plane. Asking for it
    // is a reasonable thing for a caller to do and must not produce a NaN.
    Camera camera = awkward_camera();
    const d1::Vec3 point = camera.screen_to_world({ 640.0f, 360.0f }, 0.0f);

    CHECK(std::isfinite(point.x));
    CHECK(std::isfinite(point.y));
    CHECK(std::isfinite(point.z));
    CHECK_GT(d1::dot(point - camera.position(), camera.forward()), 1000.0f);
}

// -------------------------------------------------------------------- picking

D1_TEST(the_ray_through_the_centre_of_the_screen_is_the_camera_forward) {
    Camera camera = awkward_camera();
    const d1::Ray ray = camera.ray_from_screen({ 640.0f, 360.0f });

    CHECK_NEARLY_EQ(ray.direction, camera.forward(), 1e-4f);
    CHECK_NEAR(d1::length(ray.direction), 1.0, 1e-5);
    // It starts on the near plane, not at the eye: nothing closer is visible.
    CHECK_NEAR(d1::dot(ray.origin - camera.position(), camera.forward()),
               camera.near_plane(), 1e-4);
}

D1_TEST(the_ray_to_the_edge_of_the_screen_leaves_at_half_the_field_of_view) {
    Camera camera = awkward_camera();

    // Independent route: the angle off centre is trigonometry, not matrices.
    const d1::Ray top = camera.ray_from_screen({ 640.0f, 0.0f });
    CHECK_NEAR(std::acos(d1::clamp(d1::dot(top.direction, camera.forward()), -1.0f, 1.0f)),
               d1::radians(30.0f), 1e-3);

    const d1::Ray right = camera.ray_from_screen({ 1280.0f, 360.0f });
    CHECK_NEAR(std::acos(d1::clamp(d1::dot(right.direction, camera.forward()), -1.0f, 1.0f)),
               std::atan(std::tan(d1::radians(30.0f)) * camera.aspect()), 1e-3);
}

D1_TEST(orthographic_rays_are_parallel_and_perspective_rays_are_not) {
    Camera perspective = awkward_camera();
    const d1::Ray a = perspective.ray_from_screen({ 100.0f, 100.0f });
    const d1::Ray b = perspective.ray_from_screen({ 1100.0f, 600.0f });
    CHECK_LT(d1::dot(a.direction, b.direction), 0.99f);     // they fan out
    CHECK_NEAR(d1::length(a.origin - b.origin), 0.0, 0.2);  // from nearly one point

    Camera ortho = awkward_camera();
    ortho.set_orthographic(5.0f, 0.1f, 100.0f);
    const d1::Ray c = ortho.ray_from_screen({ 100.0f, 100.0f });
    const d1::Ray d = ortho.ray_from_screen({ 1100.0f, 600.0f });
    CHECK_NEARLY_EQ(c.direction, d.direction, 1e-5f);       // parallel
    CHECK_NEARLY_EQ(c.direction, ortho.forward(), 1e-5f);
    CHECK_GT(d1::length(c.origin - d.origin), 1.0f);        // origins differ instead
}

D1_TEST(the_ray_under_the_cursor_hits_what_is_drawn_under_the_cursor) {
    // The two halves of picking, checked against each other: project a sphere's
    // centre to a pixel, then cast the ray back through that pixel and require
    // that it hits. Either one alone could be self-consistently wrong.
    Camera camera = awkward_camera();
    d1::Random rng(777);

    int tested = 0;
    for (int i = 0; i < 300; ++i) {
        const d1::Sphere sphere{ { rng.range(-30.0f, 30.0f), rng.range(-30.0f, 30.0f),
                                   rng.range(-30.0f, 30.0f) },
                                 0.5f };

        d1::Vec3 screen;
        if (!camera.world_to_screen(sphere.center, screen)) continue;
        if (screen.x < 0.0f || screen.x > 1280.0f || screen.y < 0.0f || screen.y > 720.0f) continue;

        const d1::RayHit hit = d1::raycast(camera.ray_from_screen({ screen.x, screen.y }), sphere);
        CHECK(hit.hit);
        ++tested;
    }
    CHECK_GT(tested, 20);   // the loop actually exercised something
}

// -------------------------------------------------------------------- culling

D1_TEST(the_frustum_agrees_with_the_clip_box_it_came_from) {
    // The six planes are an optimisation of one definition: a point is visible
    // when its clip coordinates are inside the box. Brute force says whether
    // the optimisation is faithful.
    Camera camera = awkward_camera();
    const d1::Frustum frustum = camera.frustum();
    d1::Random rng(12345);

    int disagreements = 0;
    for (int i = 0; i < 20000; ++i) {
        const d1::Vec3 p{ rng.range(-60.0f, 60.0f), rng.range(-60.0f, 60.0f),
                          rng.range(-60.0f, 60.0f) };

        const d1::Vec4 clip = camera.view_projection() * d1::Vec4{ p.x, p.y, p.z, 1.0f };
        const bool by_definition = clip.w > 0.0f && std::fabs(clip.x) <= clip.w &&
                                   std::fabs(clip.y) <= clip.w && clip.z >= 0.0f &&
                                   clip.z <= clip.w;

        if (d1::contains(frustum, p) != by_definition) ++disagreements;
    }
    CHECK_EQ(disagreements, 0);
}

D1_TEST(the_frustum_culls_what_is_behind_and_keeps_what_is_far) {
    Camera camera = awkward_camera();
    const d1::Frustum frustum = camera.frustum();

    CHECK(d1::overlaps(frustum, d1::Sphere{ { -2.0f, 1.0f, -6.0f }, 1.0f }));
    CHECK(!d1::overlaps(frustum,
                        d1::Sphere{ camera.position() - camera.forward() * 20.0f, 1.0f }));

    // 200 km down the view axis and still not culled, because the perspective
    // frustum has no far plane to cull against.
    CHECK(d1::overlaps(frustum,
                       d1::Sphere{ camera.position() + camera.forward() * 200000.0f, 500.0f }));

    // The orthographic one does have a far plane, and uses it.
    Camera ortho = awkward_camera();
    ortho.set_orthographic(5.0f, 0.1f, 100.0f);
    CHECK(!d1::overlaps(ortho.frustum(),
                        d1::Sphere{ ortho.position() + ortho.forward() * 200.0f, 1.0f }));
}

// ------------------------------------------------------------------ the cache

D1_TEST(every_setter_rebuilds_the_matrices_it_affects) {
    // The matrices are cached, so the bug this guards against is a setter that
    // forgets to rebuild: everything keeps working and the view is one change
    // out of date. A stale view matrix looks exactly like a movement bug.
    Camera camera;
    camera.set_viewport(800, 600);
    camera.set_perspective(d1::radians(60.0f), 0.1f);

    const d1::Mat4 start = camera.view_projection();

    camera.set_position({ 1.0f, 2.0f, 3.0f });
    CHECK(!d1::nearly_equal(camera.view_projection(), start, 1e-6f));

    const d1::Mat4 moved = camera.view_projection();
    camera.set_orientation(d1::quat_from_axis_y(d1::radians(30.0f)));
    CHECK(!d1::nearly_equal(camera.view_projection(), moved, 1e-6f));

    const d1::Mat4 turned = camera.view_projection();
    camera.set_fov_y(d1::radians(90.0f));
    CHECK(!d1::nearly_equal(camera.view_projection(), turned, 1e-6f));

    const d1::Mat4 zoomed = camera.view_projection();
    camera.set_viewport(1600, 600);
    CHECK(!d1::nearly_equal(camera.view_projection(), zoomed, 1e-6f));

    const d1::Mat4 resized = camera.view_projection();
    camera.set_near_plane(1.0f);
    CHECK(!d1::nearly_equal(camera.view_projection(), resized, 1e-6f));

    // The inverse is cached alongside, so it must not be left behind either.
    const d1::Mat4 product = camera.inverse_view_projection() * camera.view_projection();
    CHECK(d1::nearly_equal(product, d1::mat4_identity, 1e-3f));
}

D1_TEST(view_projection_is_the_product_of_the_two_it_caches) {
    Camera camera = awkward_camera();
    CHECK(d1::nearly_equal(camera.view_projection(),
                           camera.projection() * camera.view(), 1e-4f));
}

D1_TEST(switching_projection_mode_switches_what_far_plane_means) {
    Camera camera;
    camera.set_perspective(d1::radians(50.0f), 0.2f);
    CHECK(camera.projection_mode() == Projection::Perspective);
    CHECK_NEAR(camera.fov_y(), d1::radians(50.0f), 1e-6);
    CHECK_NEAR(camera.near_plane(), 0.2, 1e-6);
    CHECK(std::isinf(camera.far_plane()));

    camera.set_orthographic(8.0f, 0.5f, 250.0f);
    CHECK(camera.projection_mode() == Projection::Orthographic);
    CHECK_NEAR(camera.half_height(), 8.0, 1e-6);
    CHECK_NEAR(camera.near_plane(), 0.5, 1e-6);
    CHECK_NEAR(camera.far_plane(), 250.0, 1e-6);
}
