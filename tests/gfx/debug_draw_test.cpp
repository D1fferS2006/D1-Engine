// tests/gfx/debug_draw_test.cpp
//
// Queuing a shape is pure arithmetic and touches no OpenGL, so all of the shape
// generation tests here with no window. Only flush() needs a context, and that
// is judged by looking at examples/07_camera.
//
// What is worth pinning down is that each shape is the shape it claims to be —
// a box whose corners are the box's corners, a sphere whose points are one
// radius out, a frustum whose corners lie on the frustum's own planes. A debug
// view that draws the wrong shape is worse than none, because it is trusted:
// the whole point of it is to be believed over the code.

#include "d1/gfx/debug_draw.h"
#include "d1/math/intersect.h"
#include "d1/math/scalar.h"
#include "tests/test.h"

#include <cmath>

using d1::gfx::Camera;
using d1::gfx::DebugDraw;
using d1::gfx::DebugVertex;

namespace {

// Does this position appear among the queued vertices?
int times_present(const DebugDraw& debug, d1::Vec3 point, float tolerance = 1e-4f) {
    int count = 0;
    for (const DebugVertex& v : debug.vertices()) {
        if (d1::nearly_equal(v.position, point, tolerance)) ++count;
    }
    return count;
}

}  // namespace

D1_TEST(a_line_is_two_vertices_carrying_their_colour) {
    DebugDraw debug;
    const d1::Vec3 from{ 1.0f, 2.0f, 3.0f };
    const d1::Vec3 to{ -4.0f, 5.0f, 6.0f };
    const d1::Vec3 red{ 1.0f, 0.0f, 0.0f };
    debug.line(from, to, red);

    REQUIRE_EQ(debug.queued_lines(), size_t(1));
    REQUIRE_EQ(debug.vertices().size(), size_t(2));
    CHECK_NEARLY_EQ(debug.vertices()[0].position, from, 1e-6f);
    CHECK_NEARLY_EQ(debug.vertices()[1].position, to, 1e-6f);
    CHECK_NEARLY_EQ(debug.vertices()[0].colour, red, 1e-6f);
    CHECK_NEARLY_EQ(debug.vertices()[1].colour, red, 1e-6f);
}

D1_TEST(clearing_empties_the_queue) {
    DebugDraw debug;
    debug.line(d1::axis::zero, d1::axis::one, d1::axis::one);
    debug.line(d1::axis::zero, d1::axis::up, d1::axis::one);
    REQUIRE_EQ(debug.queued_lines(), size_t(2));

    debug.clear();
    CHECK_EQ(debug.queued_lines(), size_t(0));
}

// ------------------------------------------------------------------- boxes

D1_TEST(a_box_is_twelve_edges_over_eight_corners) {
    DebugDraw debug;
    const d1::AABB bounds{ { -1.0f, -2.0f, -3.0f }, { 4.0f, 5.0f, 6.0f } };
    debug.box(bounds, d1::axis::one);

    CHECK_EQ(debug.queued_lines(), size_t(12));

    // Three edges meet at every corner of a box, so each of the eight corners
    // must turn up exactly three times. That catches a wrong edge table, which
    // still draws twelve lines and looks like a cage with a diagonal in it.
    for (float x : { bounds.min.x, bounds.max.x }) {
        for (float y : { bounds.min.y, bounds.max.y }) {
            for (float z : { bounds.min.z, bounds.max.z }) {
                const d1::Vec3 corner{ x, y, z };
                CHECK_EQ(times_present(debug, corner), 3);
            }
        }
    }

    // And nothing was drawn anywhere else.
    for (const DebugVertex& v : debug.vertices()) {
        CHECK(d1::overlaps(bounds, d1::AABB{ v.position, v.position }));
    }
}

D1_TEST(every_box_edge_runs_along_one_axis_only) {
    // A box's edges are axis-aligned. If two differ on more than one axis, the
    // edge table has joined corners that are not neighbours — a diagonal across
    // a face, which reads as a cage and is wrong.
    DebugDraw debug;
    debug.box(d1::AABB{ { -1.0f, -1.0f, -1.0f }, { 1.0f, 2.0f, 3.0f } }, d1::axis::one);

    for (size_t i = 0; i < debug.vertices().size(); i += 2) {
        const d1::Vec3 a = debug.vertices()[i].position;
        const d1::Vec3 b = debug.vertices()[i + 1].position;
        int differing = 0;
        if (std::fabs(a.x - b.x) > 1e-5f) ++differing;
        if (std::fabs(a.y - b.y) > 1e-5f) ++differing;
        if (std::fabs(a.z - b.z) > 1e-5f) ++differing;
        CHECK_EQ(differing, 1);
    }
}

D1_TEST(an_unrotated_obb_draws_the_same_box_as_an_aabb) {
    const d1::AABB bounds{ { -1.0f, -2.0f, -3.0f }, { 4.0f, 5.0f, 6.0f } };

    DebugDraw from_aabb;
    from_aabb.box(bounds, d1::axis::one);

    DebugDraw from_obb;
    from_obb.box(d1::obb_from_aabb(bounds), d1::axis::one);

    REQUIRE_EQ(from_aabb.vertices().size(), from_obb.vertices().size());
    for (size_t i = 0; i < from_aabb.vertices().size(); ++i) {
        CHECK_NEARLY_EQ(from_obb.vertices()[i].position, from_aabb.vertices()[i].position, 1e-4f);
    }
}

D1_TEST(a_rotated_box_keeps_its_corners_the_right_distance_out) {
    DebugDraw debug;
    const d1::OBB bounds{ { 5.0f, 1.0f, -2.0f },
                          { 1.0f, 2.0f, 3.0f },
                          d1::quat_from_axis_angle(d1::normalize(d1::Vec3{ 1.0f, 1.0f, 0.0f }),
                                                   d1::radians(37.0f)) };
    debug.box(bounds, d1::axis::one);

    // Rotation moves corners but cannot change how far they are from the
    // centre — that is what makes it a rotation rather than a shear.
    const float expected = d1::length(bounds.half_extents);
    for (const DebugVertex& v : debug.vertices()) {
        CHECK_NEAR(d1::length(v.position - bounds.center), expected, 1e-4);
    }
    CHECK_EQ(debug.queued_lines(), size_t(12));
}

// ----------------------------------------------------------------- spheres

D1_TEST(every_point_of_a_sphere_is_one_radius_out) {
    DebugDraw debug;
    const d1::Sphere ball{ { 2.0f, -1.0f, 4.0f }, 3.5f };
    debug.sphere(ball, d1::axis::one, 24);

    CHECK_EQ(debug.queued_lines(), size_t(24 * 3));   // three rings
    for (const DebugVertex& v : debug.vertices()) {
        CHECK_NEAR(d1::length(v.position - ball.center), ball.radius, 1e-3);
    }
}

D1_TEST(the_three_rings_lie_in_three_different_planes) {
    // Two rings in the same plane still pass a radius check and still touch all
    // three axes, while looking like a disc with a hoop through it. The only
    // way to catch it is to pin each ring to its own plane: the rings are
    // emitted in a repeating group of three, so ring N's vertices must all be
    // flat in axis N.
    DebugDraw debug;
    const int segments = 8;
    debug.sphere(d1::Sphere{ d1::axis::zero, 1.0f }, d1::axis::one, segments);

    REQUIRE_EQ(debug.vertices().size(), size_t(segments * 3 * 2));
    for (size_t i = 0; i < debug.vertices().size(); ++i) {
        const d1::Vec3 p = debug.vertices()[i].position;
        switch ((i / 2) % 3) {
            case 0: CHECK_NEAR(p.z, 0.0, 1e-5); break;   // the XY ring is flat in z
            case 1: CHECK_NEAR(p.y, 0.0, 1e-5); break;   // the XZ ring is flat in y
            case 2: CHECK_NEAR(p.x, 0.0, 1e-5); break;   // the YZ ring is flat in x
        }
    }
}

D1_TEST(a_sphere_cannot_be_asked_for_fewer_than_three_segments) {
    // Two segments is a line, and a negative count would loop forever or
    // divide by zero depending on the day.
    DebugDraw debug;
    debug.sphere(d1::Sphere{ d1::axis::zero, 1.0f }, d1::axis::one, 0);
    CHECK_GE(debug.queued_lines(), size_t(9));
}

D1_TEST(a_capsule_is_two_caps_and_four_shaft_lines) {
    DebugDraw debug;
    const d1::Capsule capsule{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 4.0f, 0.0f }, 1.0f };
    debug.capsule(capsule, d1::axis::one, 8);

    CHECK_EQ(debug.queued_lines(), size_t(8 * 3 * 2 + 4));

    // Every point belongs to one cap or the shaft, so none may be further from
    // the inner segment than the radius.
    for (const DebugVertex& v : debug.vertices()) {
        const d1::Vec3 closest = d1::closest_point_on_segment(capsule.a, capsule.b, v.position);
        CHECK_LE(d1::length(v.position - closest), capsule.radius + 1e-3f);
    }
}

// -------------------------------------------------------- rays, axes, grid

D1_TEST(a_ray_is_drawn_from_its_origin_for_the_length_asked_for) {
    DebugDraw debug;
    const d1::Ray ray{ { 1.0f, 2.0f, 3.0f }, d1::normalize(d1::Vec3{ 1.0f, 1.0f, 0.0f }) };
    debug.ray(ray, 10.0f, d1::axis::one);

    REQUIRE_EQ(debug.queued_lines(), size_t(1));
    CHECK_NEARLY_EQ(debug.vertices()[0].position, ray.origin, 1e-5f);
    CHECK_NEAR(d1::length(debug.vertices()[1].position - ray.origin), 10.0, 1e-4);
}

D1_TEST(axes_are_red_green_blue_down_x_y_z) {
    // The convention every tool uses. Getting it wrong makes every orientation
    // bug twice as hard, because the thing you are checking against is lying.
    DebugDraw debug;
    debug.axes(d1::axis::zero, d1::quat_identity, 2.0f);

    REQUIRE_EQ(debug.queued_lines(), size_t(3));

    const d1::Vec3 x_end = debug.vertices()[1].position;
    const d1::Vec3 y_end = debug.vertices()[3].position;
    const d1::Vec3 z_end = debug.vertices()[5].position;

    const d1::Vec3 along_x{ 2.0f, 0.0f, 0.0f };
    const d1::Vec3 along_y{ 0.0f, 2.0f, 0.0f };
    const d1::Vec3 along_z{ 0.0f, 0.0f, 2.0f };
    CHECK_NEARLY_EQ(x_end, along_x, 1e-5f);
    CHECK_NEARLY_EQ(y_end, along_y, 1e-5f);
    CHECK_NEARLY_EQ(z_end, along_z, 1e-5f);

    CHECK_GT(debug.vertices()[0].colour.x, 0.9f);   // red down x
    CHECK_GT(debug.vertices()[2].colour.y, 0.9f);   // green down y
    CHECK_GT(debug.vertices()[4].colour.z, 0.9f);   // blue down z
}

D1_TEST(a_rotated_set_of_axes_follows_the_rotation) {
    DebugDraw debug;
    debug.axes(d1::Vec3{ 1.0f, 0.0f, 0.0f },
               d1::quat_from_axis_y(d1::radians(90.0f)), 1.0f);

    // Turning a quarter turn about up takes +X to -Z.
    const d1::Vec3 expected{ 1.0f, 0.0f, -1.0f };
    CHECK_NEARLY_EQ(debug.vertices()[1].position, expected, 1e-5f);
}

D1_TEST(a_grid_draws_a_line_each_way_per_step) {
    DebugDraw debug;
    debug.grid(10.0f, 5.0f, d1::axis::one);   // -10, -5, 0, 5, 10 = 5 each way
    CHECK_EQ(debug.queued_lines(), size_t(10));

    // A spacing of zero would loop forever rather than draw nothing.
    DebugDraw empty;
    empty.grid(10.0f, 0.0f, d1::axis::one);
    CHECK_EQ(empty.queued_lines(), size_t(0));
}

// --------------------------------------------------------------- frustums

D1_TEST(a_drawn_frustum_has_its_corners_on_the_frustum_planes) {
    // The claim that matters: the lines drawn are the volume being culled
    // against, not merely a box near it. Checked against the planes the camera
    // itself hands to a culling loop.
    Camera camera;
    camera.set_viewport(1280, 720);
    camera.set_perspective(d1::radians(60.0f), 0.1f);
    camera.set_position({ 3.0f, 4.0f, 5.0f });
    camera.look_at({ -2.0f, 1.0f, -6.0f });

    DebugDraw debug;
    debug.frustum(camera, 40.0f, d1::axis::one);
    CHECK_EQ(debug.queued_lines(), size_t(12));

    const d1::Frustum frustum = camera.frustum();
    for (const DebugVertex& v : debug.vertices()) {
        // Inside every side plane...
        for (int plane : { d1::frustum::left, d1::frustum::right, d1::frustum::bottom,
                           d1::frustum::top }) {
            CHECK_GE(d1::signed_distance(frustum.planes[plane], v.position), -1e-2f);
        }
        // ...and exactly on two of them, which is what makes it a corner.
        int touching = 0;
        for (int plane : { d1::frustum::left, d1::frustum::right, d1::frustum::bottom,
                           d1::frustum::top }) {
            if (std::fabs(d1::signed_distance(frustum.planes[plane], v.position)) < 1e-2f)
                ++touching;
        }
        CHECK_EQ(touching, 2);
    }
}

D1_TEST(a_drawn_frustum_stops_at_the_distance_it_was_given) {
    // The far plane is at infinity, so there is no far end to find — the
    // distance is not a hint, it is the only thing deciding where the far face
    // goes. Unprojecting the far clip corners instead returns points a million
    // metres away.
    Camera camera;
    camera.set_viewport(800, 600);
    camera.set_perspective(d1::radians(70.0f), 0.25f);

    DebugDraw debug;
    debug.frustum(camera, 60.0f, d1::axis::one);

    float nearest = 1e9f, furthest = 0.0f;
    for (const DebugVertex& v : debug.vertices()) {
        const float along = d1::dot(v.position - camera.position(), camera.forward());
        nearest  = d1::min(nearest, along);
        furthest = d1::max(furthest, along);
    }
    CHECK_NEAR(nearest, camera.near_plane(), 1e-3);
    CHECK_NEAR(furthest, 60.0, 1e-2);
}

D1_TEST(a_perspective_frustum_widens_and_an_orthographic_one_does_not) {
    const auto face_width = [](const DebugDraw& debug, bool far_face) {
        // Corners 0-3 are the near face and 4-7 the far one; the first line of
        // each group runs along the top edge.
        const size_t base = far_face ? 1 : 0;
        return d1::length(debug.vertices()[base * 2 + 1].position -
                          debug.vertices()[base * 2].position);
    };

    Camera perspective;
    perspective.set_viewport(1280, 720);
    perspective.set_perspective(d1::radians(60.0f), 0.1f);
    DebugDraw wedge;
    wedge.frustum(perspective, 50.0f, d1::axis::one);
    CHECK_GT(face_width(wedge, true), face_width(wedge, false) * 10.0f);

    Camera ortho;
    ortho.set_viewport(1280, 720);
    ortho.set_orthographic(10.0f, 0.1f, 100.0f);
    DebugDraw boxy;
    boxy.frustum(ortho, 50.0f, d1::axis::one);
    CHECK_NEAR(face_width(boxy, true), face_width(boxy, false), 1e-3);
}

D1_TEST(shapes_accumulate_rather_than_replacing_each_other) {
    // Queuing during a frame and drawing once at the end only works if each
    // call adds to the list.
    DebugDraw debug;
    debug.box(d1::AABB{ { 0, 0, 0 }, { 1, 1, 1 } }, d1::axis::one);
    debug.sphere(d1::Sphere{ d1::axis::zero, 1.0f }, d1::axis::one, 8);
    debug.ray(d1::Ray{ d1::axis::zero, d1::axis::up }, 5.0f, d1::axis::one);

    CHECK_EQ(debug.queued_lines(), size_t(12 + 8 * 3 + 1));
}
