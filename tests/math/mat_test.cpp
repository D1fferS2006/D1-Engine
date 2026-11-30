// tests/math/mat_test.cpp

#include "d1/math/mat.h"
#include "tests/test.h"

using namespace d1;

namespace {
// A transform with rotation, non-uniform scale and translation all at once —
// the case where a mistake in any one of them shows up.
const Quat sample_rotation = quat_from_euler(0.4f, -1.1f, 0.7f);
const Vec3 sample_scale{ 2.0f, 0.5f, 1.5f };
const Vec3 sample_translation{ 5.0f, -2.0f, 3.0f };
const Mat4 sample = mat4_trs(sample_translation, sample_rotation, sample_scale);
}  // namespace

D1_TEST(mat_layout_is_column_major_for_opengl) {
    // This is what makes data() safe to hand straight to glUniformMatrix4fv
    // with transpose = GL_FALSE. If it ever stops holding, every shader breaks
    // at once and the cause is invisible.
    const Mat4 m = mat4_from_columns({1, 2, 3, 4}, {5, 6, 7, 8},
                                     {9, 10, 11, 12}, {13, 14, 15, 16});
    for (int i = 0; i < 16; ++i) CHECK_EQ(data(m)[i], float(i + 1));

    CHECK_EQ(m[2][1], 10.0f);                  // column 2, row 1
    CHECK_EQ(row(m, 1), (Vec4{2, 6, 10, 14}));
    CHECK_EQ(mat3_from_rows({1, 2, 3}, {4, 5, 6}, {7, 8, 9})[0], (Vec3{1, 4, 7}));
}

D1_TEST(mat_identity_changes_nothing) {
    CHECK_EQ(transform_point(mat4_identity, Vec3{3, -1, 7}), (Vec3{3, -1, 7}));
    CHECK_EQ(mat4_identity * mat4_identity, mat4_identity);
    CHECK_EQ(determinant(mat4_identity), 1.0f);
}

D1_TEST(mat_multiply_applies_the_right_hand_side_first) {
    const Mat4 translate = mat4_translation({10, 0, 0});
    const Mat4 scale = mat4_scale(2.0f);

    // Scale first, then translate: the point doubles, then moves 10.
    CHECK_NEARLY_EQ(transform_point(translate * scale, Vec3{1, 0, 0}), (Vec3{12, 0, 0}), 1e-5f);
    // The other way round, the translation gets scaled too.
    CHECK_NEARLY_EQ(transform_point(scale * translate, Vec3{1, 0, 0}), (Vec3{22, 0, 0}), 1e-5f);
}

D1_TEST(mat_points_move_but_directions_do_not) {
    const Mat4 t = mat4_translation({10, 0, 0});
    CHECK_EQ(transform_point(t, Vec3{1, 0, 0}), (Vec3{11, 0, 0}));
    // Using transform_point on a velocity or a normal is one of the most
    // common bugs in 3D code, and this is the difference it makes.
    CHECK_EQ(transform_direction(t, Vec3{1, 0, 0}), (Vec3{1, 0, 0}));
}

D1_TEST(mat_transpose_and_determinant) {
    CHECK_EQ(transpose(transpose(sample)), sample);
    CHECK_NEAR(determinant(mat4_scale(Vec3{2, 3, 4})), 24.0f, 1e-4);
    // Rotation does not change volume; scale multiplies it.
    CHECK_NEAR(determinant(mat4_from_quat(sample_rotation)), 1.0f, 1e-4);
    CHECK_NEAR(determinant(sample), 2.0f * 0.5f * 1.5f, 1e-4);
}

D1_TEST(mat_inverse_undoes_the_matrix) {
    CHECK_NEARLY_EQ(sample * inverse(sample), mat4_identity, 1e-4f);
    CHECK_NEARLY_EQ(inverse(sample) * sample, mat4_identity, 1e-4f);
    const Vec3 p{1, 2, -0.5f};
    CHECK_NEARLY_EQ(transform_point(inverse(sample), transform_point(sample, p)), p, 1e-4f);
}

D1_TEST(mat_inverse_of_a_flattening_matrix_is_the_identity) {
    // A matrix that squashes space flat cannot be undone. Returning the
    // identity keeps the frame rendering visibly wrong; returning NaN would
    // spread silently through everything it touched.
    CHECK_EQ(inverse(mat4_scale(Vec3{1, 0, 1})), mat4_identity);
    CHECK_EQ(inverse(Mat3{{{1, 0, 0}, {2, 0, 0}, {0, 0, 1}}}), mat3_identity);
}

D1_TEST(mat_trs_scales_then_rotates_then_translates) {
    const Vec3 p{1, 2, -0.5f};
    CHECK_NEARLY_EQ(transform_point(sample, p),
                    rotate(sample_rotation, p * sample_scale) + sample_translation, 1e-4f);
}

D1_TEST(mat_from_quat_agrees_with_rotating_directly) {
    for (float a : { -2.0f, -0.3f, 0.0f, 0.9f, 2.5f }) {
        const Quat q = quat_from_euler(a * 0.5f, a, -a * 0.3f);
        CHECK_NEARLY_EQ(transform_point(mat4_from_quat(q), Vec3{1, 2, -0.5f}),
                        rotate(q, Vec3{1, 2, -0.5f}), 1e-4f);
    }
}

D1_TEST(mat_quat_round_trips_through_a_matrix) {
    // Shepperd's method picks one of four formulas depending on which is
    // numerically safest, so these angles are spread out to reach all of them.
    for (float a : { -2.8f, -1.0f, 0.0f, 0.6f, 3.0f }) {
        const Quat q = normalize(quat_from_euler(a * 0.3f, a, a * 0.8f));
        CHECK(same_rotation(quat_from_mat3(mat3_from_quat(q)), q, 1e-4f));
        CHECK(same_rotation(quat_from_mat4(mat4_from_quat(q)), q, 1e-4f));
    }
}

D1_TEST(mat_decompose_recovers_what_trs_was_built_from) {
    Vec3 translation, scale;
    Quat rotation;
    decompose(sample, translation, rotation, scale);

    CHECK_NEARLY_EQ(translation, sample_translation, 1e-4f);
    CHECK_NEARLY_EQ(scale, sample_scale, 1e-4f);
    CHECK(same_rotation(rotation, sample_rotation, 1e-3f));
    CHECK_NEARLY_EQ(mat4_trs(translation, rotation, scale), sample, 1e-4f);
}

D1_TEST(mat_decompose_records_a_mirror_as_a_negative_scale) {
    // No rotation can turn a left hand into a right hand, so a mirroring
    // transform has to record the flip somewhere. It goes into the scale.
    const Mat4 mirrored = mat4_trs({0, 0, 0}, quat_identity, {-1, 1, 1});
    Vec3 translation, scale;
    Quat rotation;
    decompose(mirrored, translation, rotation, scale);

    CHECK_LT(scale.x, 0.0f);
    CHECK_NEARLY_EQ(mat4_trs(translation, rotation, scale), mirrored, 1e-4f);
}

D1_TEST(mat_look_at_builds_a_view_matrix) {
    const Mat4 view = look_at({0, 0, 5}, {0, 0, 0});

    CHECK_NEARLY_EQ(transform_point(view, Vec3{0, 0, 5}), (Vec3{}), 1e-5f);       // eye at origin
    CHECK_NEARLY_EQ(transform_point(view, Vec3{}), (Vec3{0, 0, -5}), 1e-5f);      // target down -Z
    CHECK_NEARLY_EQ(transform_direction(view, axis::up), axis::up, 1e-5f);
    CHECK_NEARLY_EQ(transform_point(inverse(view), Vec3{}), (Vec3{0, 0, 5}), 1e-4f);
}

D1_TEST(mat_look_at_survives_looking_straight_down) {
    // Looking along the up vector leaves no unique "right" direction. Without
    // the fallback this produces a matrix full of NaN.
    CHECK_NEARLY_EQ(transform_point(look_at({0, 5, 0}, {0, 0, 0}), Vec3{}),
                    (Vec3{0, 0, -5}), 1e-4f);
    CHECK_NEARLY_EQ(transform_point(look_at({0, -5, 0}, {0, 0, 0}), Vec3{}),
                    (Vec3{0, 0, -5}), 1e-4f);
}

D1_TEST(mat_perspective_is_reversed_z_with_an_infinite_far_plane) {
    const Mat4 proj = perspective(radians(60.0f), 16.0f / 9.0f, 0.1f);

    // Near maps to 1 and distance falls toward 0 — backwards from the textbook
    // version, and the whole reason depth precision holds up at range.
    CHECK_NEAR(transform_perspective(proj, Vec3{0, 0, -0.1f}).z, 1.0f, 1e-5);

    float previous = 2.0f;
    for (float d : { 0.1f, 1.0f, 10.0f, 1000.0f, 1.0e6f }) {
        const float depth = transform_perspective(proj, Vec3{0, 0, -d}).z;
        CHECK_LT(depth, previous);      // strictly decreasing with distance
        CHECK_GT(depth, 0.0f);          // and never reaching zero
        previous = depth;
    }

    // The vertical field of view is what was asked for: a point at the top
    // edge of the frustum lands exactly on the top of the screen.
    CHECK_NEAR(transform_perspective(proj,
                   Vec3{0, 0.1f * std::tan(radians(30.0f)), -0.1f}).y, 1.0f, 1e-4);
    // And the aspect ratio squeezes x by exactly that much.
    CHECK_NEAR(transform_perspective(proj,
                   Vec3{0.1f * std::tan(radians(30.0f)) * (16.0f / 9.0f), 0, -0.1f}).x,
               1.0f, 1e-4);
}

D1_TEST(mat_ortho_maps_the_box_to_the_unit_cube) {
    const Mat4 o = ortho(-10, 10, -5, 5, 1.0f, 101.0f);
    CHECK_NEAR(transform_perspective(o, Vec3{0, 0, -1.0f}).z, 0.0f, 1e-5);    // near -> 0
    CHECK_NEAR(transform_perspective(o, Vec3{0, 0, -101.0f}).z, 1.0f, 1e-5);  // far  -> 1
    CHECK_NEAR(transform_perspective(o, Vec3{10, 0, -50.0f}).x, 1.0f, 1e-5);
    CHECK_NEAR(transform_perspective(o, Vec3{0, -5, -50.0f}).y, -1.0f, 1e-5);
    // No perspective: distance does not change the size of anything.
    CHECK_NEAR(transform_perspective(o, Vec3{5, 0, -2.0f}).x,
               transform_perspective(o, Vec3{5, 0, -99.0f}).x, 1e-5);
}

D1_TEST(mat_ortho_2d_uses_pixels_with_the_origin_top_left) {
    const Mat4 o = ortho_2d(800, 600);
    CHECK_NEARLY_EQ(xy(transform_perspective(o, Vec3{})), (Vec2{-1, 1}), 1e-5f);
    CHECK_NEARLY_EQ(xy(transform_perspective(o, Vec3{800, 600, 0})), (Vec2{1, -1}), 1e-5f);
    CHECK_NEARLY_EQ(xy(transform_perspective(o, Vec3{400, 300, 0})), (Vec2{0, 0}), 1e-5f);
}

D1_TEST(mat_normal_matrix_keeps_normals_perpendicular) {
    // Under a non-uniform scale the model matrix tilts normals the wrong way
    // and lighting goes visibly wrong. This is the matrix that fixes it.
    const Mat4 squashed = mat4_trs({0, 0, 0}, quat_from_axis_y(0.7f), {1.0f, 0.25f, 1.0f});
    const Vec3 tangent = normalize(Vec3{1, 1, 0});
    const Vec3 normal = normalize(Vec3{-1, 1, 0});  // perpendicular to the tangent

    const Vec3 moved_tangent = normalize(transform_direction(squashed, tangent));
    const Vec3 wrong = normalize(transform_direction(squashed, normal));
    const Vec3 right = normalize(normal_matrix(squashed) * normal);

    CHECK_GT(std::fabs(dot(moved_tangent, wrong)), 0.01f);   // the naive way is wrong
    CHECK_NEAR(dot(moved_tangent, right), 0.0f, 1e-4);       // and this is right

    // For a pure rotation it is the same matrix back, so nothing is paid for.
    const Mat4 rotation_only = mat4_from_quat(sample_rotation);
    CHECK_NEARLY_EQ(normal_matrix(rotation_only), mat3_from_mat4(rotation_only), 1e-4f);
}

D1_TEST(mat3_operations) {
    const Mat3 m = mat3_from_quat(sample_rotation) * Mat3{{{2, 0, 0}, {0, 3, 0}, {0, 0, 4}}};
    CHECK_NEARLY_EQ(m * inverse(m), mat3_identity, 1e-4f);
    CHECK_EQ(transpose(transpose(m)), m);
    CHECK_NEAR(determinant(m), 24.0f, 1e-3);
    CHECK_EQ(mat3_from_mat4(mat4_from_mat3(m)), m);
}
