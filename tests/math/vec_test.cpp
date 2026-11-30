// tests/math/vec_test.cpp

#include "d1/math/vec.h"
#include "tests/test.h"

using namespace d1;

D1_TEST(vec_default_is_zero_and_aggregates_work) {
    CHECK_EQ(Vec3{}, (Vec3{0, 0, 0}));
    CHECK_EQ((Vec3{1, 2, 3}), (Vec3{.x = 1, .y = 2, .z = 3}));
    CHECK_EQ(splat3(2.0f), (Vec3{2, 2, 2}));
}

D1_TEST(vec_indexing_matches_the_members) {
    const Vec4 v{1, 2, 3, 4};
    CHECK_EQ(v[0], 1.0f);
    CHECK_EQ(v[1], 2.0f);
    CHECK_EQ(v[2], 3.0f);
    CHECK_EQ(v[3], 4.0f);
    Vec3 w{};
    w[1] = 9.0f;
    CHECK_EQ(w.y, 9.0f);
}

D1_TEST(vec_arithmetic) {
    const Vec3 a{1, 2, 3};
    const Vec3 b{4, 5, 6};
    CHECK_EQ(a + b, (Vec3{5, 7, 9}));
    CHECK_EQ(b - a, (Vec3{3, 3, 3}));
    CHECK_EQ(a * b, (Vec3{4, 10, 18}));      // componentwise, not a dot product
    CHECK_EQ(a * 2.0f, (Vec3{2, 4, 6}));
    CHECK_EQ(2.0f * a, (Vec3{2, 4, 6}));     // scalar on either side
    CHECK_EQ(b / 2.0f, (Vec3{2, 2.5f, 3}));
    CHECK_EQ(-a, (Vec3{-1, -2, -3}));

    Vec3 c = a;
    c += b; CHECK_EQ(c, (Vec3{5, 7, 9}));
    c -= b; CHECK_EQ(c, a);
    c *= 3.0f; CHECK_EQ(c, (Vec3{3, 6, 9}));
}

D1_TEST(vec_dot_and_length) {
    CHECK_EQ(dot(Vec3{1, 2, 3}, Vec3{4, 5, 6}), 32.0f);
    CHECK_EQ(dot(axis::right, axis::up), 0.0f);     // perpendicular
    CHECK_EQ(dot(axis::right, axis::right), 1.0f);
    CHECK_EQ(dot(axis::right, axis::left), -1.0f);  // opposite

    CHECK_NEAR(length(Vec3{3, 4, 0}), 5.0f, 1e-6);
    CHECK_EQ(length_squared(Vec3{3, 4, 0}), 25.0f);
    CHECK_NEAR(distance(Vec3{1, 0, 0}, Vec3{4, 4, 0}), 5.0f, 1e-6);
    CHECK_EQ(distance_squared(Vec3{1, 0, 0}, Vec3{4, 4, 0}), 25.0f);
    CHECK_EQ(length(Vec3{}), 0.0f);
}

D1_TEST(vec_normalize) {
    CHECK_NEARLY_EQ(normalize(Vec3{0, 5, 0}), axis::up, 1e-6f);
    CHECK_NEAR(length(normalize(Vec3{3, -4, 12})), 1.0f, 1e-6);
    CHECK(is_normalized(normalize(Vec3{1, 1, 1})));
    CHECK(!is_normalized(Vec3{1, 1, 1}));

    // A zero vector has no direction. Returning zero keeps the bug visible;
    // returning NaN would poison everything downstream silently.
    CHECK_EQ(normalize(Vec3{}), (Vec3{}));
    CHECK_EQ(normalize(Vec2{}), (Vec2{}));
}

D1_TEST(vec_cross_follows_the_right_hand_rule) {
    CHECK_EQ(cross(axis::right, axis::up), (Vec3{0, 0, 1}));   // X cross Y is Z
    CHECK_EQ(cross(axis::up, axis::right), (Vec3{0, 0, -1}));  // and anti-commutes
    CHECK_EQ(cross(axis::right, axis::right), (Vec3{}));       // parallel gives zero

    // The result is perpendicular to both inputs, always.
    const Vec3 a{1, 2, 3};
    const Vec3 b{-4, 0.5f, 2};
    CHECK_NEAR(dot(cross(a, b), a), 0.0f, 1e-4);
    CHECK_NEAR(dot(cross(a, b), b), 0.0f, 1e-4);
}

D1_TEST(vec2_cross_is_the_signed_area) {
    CHECK_EQ(cross(Vec2{1, 0}, Vec2{0, 1}), 1.0f);   // counter-clockwise
    CHECK_EQ(cross(Vec2{0, 1}, Vec2{1, 0}), -1.0f);  // clockwise
    CHECK_EQ(cross(Vec2{2, 0}, Vec2{2, 0}), 0.0f);   // parallel

    CHECK_EQ(perpendicular(Vec2{1, 0}), (Vec2{0, 1}));
    CHECK_EQ(dot(perpendicular(Vec2{3, -7}), Vec2{3, -7}), 0.0f);
}

D1_TEST(vec_reflect_bounces_off_a_surface) {
    // Falling down and to the right, hitting a floor: horizontal motion is
    // kept, vertical motion is reversed.
    CHECK_NEARLY_EQ(reflect(Vec3{1, -1, 0}, axis::up), (Vec3{1, 1, 0}), 1e-6f);
    // Straight down bounces straight back.
    CHECK_NEARLY_EQ(reflect(axis::down, axis::up), axis::up, 1e-6f);
    // Reflection never changes speed.
    const Vec3 v{0.3f, -0.8f, 0.5f};
    CHECK_NEAR(length(reflect(v, normalize(Vec3{0.2f, 1.0f, -0.3f}))), length(v), 1e-5);
}

D1_TEST(vec_refract_bends_and_reports_total_internal_reflection) {
    // Straight in, straight through — no bend at normal incidence.
    CHECK_NEARLY_EQ(refract(axis::down, axis::up, 1.0f), axis::down, 1e-6f);

    // A shallow ray leaving a dense medium cannot get out: total internal
    // reflection, which GLSL and this both report as a zero vector.
    const Vec3 shallow = normalize(Vec3{0.99f, -0.14f, 0.0f});
    CHECK_EQ(refract(shallow, axis::up, 2.0f), (Vec3{}));
}

D1_TEST(vec_project_and_reject_split_a_vector) {
    const Vec3 v{3, 4, 0};
    CHECK_NEARLY_EQ(project(v, axis::right), (Vec3{3, 0, 0}), 1e-6f);
    CHECK_NEARLY_EQ(reject(v, axis::right), (Vec3{0, 4, 0}), 1e-6f);
    // The two halves always add back up to the original.
    const Vec3 onto = normalize(Vec3{1, 2, -1});
    CHECK_NEARLY_EQ(project(v, onto) + reject(v, onto), v, 1e-5f);
    // And the rejection has nothing left pointing along `onto`.
    CHECK_NEAR(dot(reject(v, onto), onto), 0.0f, 1e-5);
    CHECK_EQ(project(v, Vec3{}), (Vec3{}));  // no direction to project onto
}

D1_TEST(vec_angles) {
    CHECK_NEAR(angle_between(axis::right, axis::up), half_pi, 1e-5);
    CHECK_NEAR(angle_between(axis::right, axis::right), 0.0f, 1e-3);
    CHECK_NEAR(angle_between(axis::right, axis::left), pi, 1e-3);
    // Unnormalized input must give the same answer as normalized.
    CHECK_NEAR(angle_between(Vec3{5, 0, 0}, Vec3{0, 0.01f, 0}), half_pi, 1e-5);

    CHECK_NEAR(signed_angle(Vec2{1, 0}, Vec2{0, 1}), half_pi, 1e-5);
    CHECK_NEAR(signed_angle(Vec2{0, 1}, Vec2{1, 0}), -half_pi, 1e-5);
}

D1_TEST(vec_componentwise_helpers) {
    CHECK_EQ(min(Vec3{1, 5, 3}, Vec3{4, 2, 3}), (Vec3{1, 2, 3}));
    CHECK_EQ(max(Vec3{1, 5, 3}, Vec3{4, 2, 3}), (Vec3{4, 5, 3}));
    CHECK_EQ(clamp(Vec3{-1, 7, 2}, Vec3{0, 0, 0}, Vec3{5, 5, 5}), (Vec3{0, 5, 2}));
    CHECK_EQ(abs(Vec3{-1, 2, -3}), (Vec3{1, 2, 3}));
    CHECK_EQ(max_component(Vec3{-1, 7, 2}), 7.0f);
    CHECK_EQ(min_component(Vec3{-1, 7, 2}), -1.0f);
}

D1_TEST(vec_clamp_length_keeps_the_direction) {
    const Vec3 v{3, 4, 0};  // length 5
    CHECK_NEAR(length(clamp_length(v, 1.0f)), 1.0f, 1e-5);
    CHECK_NEARLY_EQ(normalize(clamp_length(v, 1.0f)), normalize(v), 1e-5f);
    CHECK_EQ(clamp_length(v, 10.0f), v);   // already short enough, untouched
    CHECK_EQ(clamp_length(Vec3{}, 1.0f), (Vec3{}));
}

D1_TEST(vec_move_toward_and_damp) {
    CHECK_NEARLY_EQ(move_toward(Vec3{}, Vec3{10, 0, 0}, 3.0f), (Vec3{3, 0, 0}), 1e-5f);
    CHECK_EQ(move_toward(Vec3{}, Vec3{10, 0, 0}, 100.0f), (Vec3{10, 0, 0}));  // no overshoot
    CHECK_EQ(move_toward(Vec3{4, 4, 4}, Vec3{4, 4, 4}, 1.0f), (Vec3{4, 4, 4}));

    // Same frame-rate-independence property as the scalar version.
    const Vec3 target{100, 0, 0};
    Vec3 stepped{};
    for (int i = 0; i < 120; ++i) stepped = damp(stepped, target, 0.3f, 1.0f / 120.0f);
    CHECK_NEARLY_EQ(stepped, damp(Vec3{}, target, 0.3f, 1.0f), 1e-2f);
}

D1_TEST(vec_conversions_between_sizes) {
    CHECK_EQ(xy(Vec3{1, 2, 3}), (Vec2{1, 2}));
    CHECK_EQ(xyz(Vec4{1, 2, 3, 4}), (Vec3{1, 2, 3}));
    CHECK_EQ(vec3(Vec2{1, 2}, 3.0f), (Vec3{1, 2, 3}));
    CHECK_EQ(vec4(Vec3{1, 2, 3}, 4.0f), (Vec4{1, 2, 3, 4}));
}

D1_TEST(vec_axes_are_a_right_handed_y_up_set) {
    // Stated as a test so the convention cannot drift without something failing.
    CHECK_EQ(axis::forward, (Vec3{0, 0, -1}));   // -Z forward, as OpenGL and glTF have it
    CHECK_EQ(axis::up, (Vec3{0, 1, 0}));
    CHECK_EQ(cross(axis::right, axis::up), -axis::forward);
    CHECK_EQ(cross(axis::up, axis::back), axis::right);
    CHECK_EQ(cross(axis::back, axis::right), axis::up);

    // The 2D set agrees with the 3D one on the axes they share.
    CHECK_EQ(axis2::up, xy(axis::up));
    CHECK_EQ(axis2::right, xy(axis::right));
    CHECK_EQ(perpendicular(axis2::right), axis2::up);
}

D1_TEST(vec_formats_for_logging_and_test_output) {
    CHECK_EQ(std::format("{}", Vec2{1, 2}), "(1, 2)");
    CHECK_EQ(std::format("{}", Vec3{1, 2, 3}), "(1, 2, 3)");
    CHECK_EQ(std::format("{}", Vec4{1, 2, 3, 4}), "(1, 2, 3, 4)");
}
