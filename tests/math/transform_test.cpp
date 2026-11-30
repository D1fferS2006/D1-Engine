// tests/math/transform_test.cpp

#include "d1/math/transform.h"
#include "tests/test.h"

using namespace d1;

namespace {
const Transform sample{ .position = {5, -2, 3},
                        .rotation = quat_from_euler(0.4f, -1.1f, 0.7f),
                        .scale    = {2, 2, 2} };
const Vec3 point{ 1, 2, -0.5f };
}  // namespace

D1_TEST(transform_default_does_nothing) {
    CHECK_EQ(Transform{}, transform_identity);
    CHECK_EQ(transform_point(transform_identity, point), point);
    CHECK_EQ(to_matrix(transform_identity), mat4_identity);
    // Designated initialisers: naming one field leaves the others at their
    // sensible defaults, rather than at zero scale.
    const Transform moved{ .position = {0, 2, 0} };
    CHECK_EQ(moved.scale, (Vec3{1, 1, 1}));
    CHECK_EQ(moved.rotation, quat_identity);
}

D1_TEST(transform_agrees_with_its_own_matrix) {
    CHECK_NEARLY_EQ(transform_point(sample, point),
                    transform_point(to_matrix(sample), point), 1e-4f);
    CHECK_NEARLY_EQ(transform_direction(sample, point),
                    transform_direction(to_matrix(sample), point), 1e-4f);
}

D1_TEST(transform_round_trips_through_a_matrix) {
    CHECK(nearly_equal(transform_from_matrix(to_matrix(sample)), sample, 1e-3f));
}

D1_TEST(transform_rotation_only_ignores_position_and_scale) {
    CHECK_NEARLY_EQ(transform_rotation_only(sample, axis::forward),
                    rotate(sample.rotation, axis::forward), 1e-5f);
    CHECK_NEARLY_EQ(forward_of(sample), rotate(sample.rotation, axis::forward), 1e-5f);
    CHECK_NEARLY_EQ(up_of(transform_identity), axis::up, 1e-6f);
    CHECK_NEARLY_EQ(right_of(transform_identity), axis::right, 1e-6f);
}

D1_TEST(transform_inverse_undoes_it_for_uniform_scale) {
    CHECK_NEARLY_EQ(transform_point(inverse(sample), transform_point(sample, point)),
                    point, 1e-4f);
    CHECK_NEARLY_EQ(transform_point(sample, transform_point(inverse(sample), point)),
                    point, 1e-4f);
    // A zero scale cannot be inverted; it must not produce infinity.
    const Transform flattened{ .scale = {0, 1, 1} };
    CHECK_EQ(inverse(flattened).scale.x, 0.0f);
}

D1_TEST(transform_composition_matches_multiplying_the_matrices) {
    const Transform child{ .position = {0, 1, 0},
                           .rotation = quat_from_axis_y(0.9f),
                           .scale    = {0.5f, 0.5f, 0.5f} };
    CHECK_NEARLY_EQ(transform_point(sample * child, point),
                    transform_point(to_matrix(sample) * to_matrix(child), point), 1e-3f);
    // Composing with the identity on either side changes nothing.
    CHECK(nearly_equal(sample * transform_identity, sample, 1e-5f));
    CHECK(nearly_equal(transform_identity * sample, sample, 1e-5f));
}

D1_TEST(transform_lerp_blends_both_ends_exactly) {
    CHECK(nearly_equal(lerp(transform_identity, sample, 0.0f), transform_identity, 1e-4f));
    CHECK(nearly_equal(lerp(transform_identity, sample, 1.0f), sample, 1e-4f));
    CHECK_NEARLY_EQ(lerp(transform_identity, sample, 0.5f).position,
                    sample.position * 0.5f, 1e-4f);
    // Rotation blends along the short arc, so the halfway point is half the angle.
    const Transform turned{ .rotation = quat_from_axis_y(half_pi) };
    CHECK_NEAR(angle_of(lerp(transform_identity, turned, 0.5f).rotation),
               half_pi * 0.5f, 1e-4);
}

D1_TEST(transform_look_at_faces_the_target) {
    Transform t{ .position = {0, 0, 0} };
    look_at(t, Vec3{0, 0, -10});
    CHECK_NEARLY_EQ(forward_of(t), axis::forward, 1e-4f);

    look_at(t, Vec3{7, 0, 0});
    CHECK_NEARLY_EQ(forward_of(t), axis::right, 1e-4f);

    // From somewhere other than the origin, the direction is target minus
    // position — not the target itself.
    t.position = Vec3{0, 0, 10};
    look_at(t, Vec3{0, 0, 0});
    CHECK_NEARLY_EQ(forward_of(t), axis::forward, 1e-4f);
}
