// tests/math/dvec_test.cpp
//
// The double types exist for exactly one reason — keeping precision at
// distances where a float has run out — so that is what most of this checks.

#include "d1/math/dvec.h"
#include "tests/test.h"

using namespace d1;

namespace {
// Roughly the distance from the Earth to the Sun, in metres. Far enough out
// that a float has about 8 metres of resolution left.
const DVec3 far_away{ 1.5e8, 2.0e7, -9.9e7 };
}  // namespace

D1_TEST(dvec_arithmetic) {
    const DVec3 a{1, 2, 3};
    const DVec3 b{4, 5, 6};
    CHECK_EQ(a + b, (DVec3{5, 7, 9}));
    CHECK_EQ(b - a, (DVec3{3, 3, 3}));
    CHECK_EQ(a * 2.0, (DVec3{2, 4, 6}));
    CHECK_EQ(dot(a, b), 32.0);
    CHECK_EQ(cross(DVec3{1, 0, 0}, DVec3{0, 1, 0}), (DVec3{0, 0, 1}));
    CHECK_NEAR(length(DVec3{3, 4, 0}), 5.0, 1e-12);
    CHECK_EQ(normalize(DVec3{}), (DVec3{}));
    CHECK_EQ(a[1], 2.0);
}

D1_TEST(dvec_keeps_a_centimetre_at_interplanetary_distance) {
    const DVec3 one_cm_away = far_away + DVec3{0.01, 0.0, 0.0};

    // A double has about 16 significant digits. At 1.5e8 metres that leaves
    // roughly 30 nanometres of resolution, so a centimetre is comfortable —
    // but not exact, and the tolerance says so honestly rather than pretending.
    CHECK_NEAR(distance(far_away, one_cm_away), 0.01, 1e-7);

    // The same two positions in float are literally the same number. This is
    // the failure the whole file exists to prevent.
    CHECK_EQ(to_float(far_away), to_float(one_cm_away));
}

D1_TEST(dvec_rebasing_is_what_preserves_the_precision) {
    const DVec3 one_cm_away = far_away + DVec3{0.01, 0.0, 0.0};

    // Subtracting in double and narrowing the small result keeps the
    // centimetre. Narrowing first and subtracting second throws it away — and
    // that ordering is the entire job of to_local().
    CHECK_NEARLY_EQ(to_local(one_cm_away, far_away), (Vec3{0.01f, 0, 0}), 1e-6f);
    CHECK_EQ(to_float(one_cm_away) - to_float(far_away), (Vec3{}));

    CHECK_NEARLY_EQ(to_world(to_local(one_cm_away, far_away), far_away), one_cm_away, 1e-6);
    CHECK_EQ(to_local(far_away, far_away), (Vec3{}));
}

D1_TEST(dvec_conversions_widen_exactly) {
    // Every float is exactly representable as a double, so this direction
    // never loses anything.
    for (float v : { 0.0f, 1.0f, -3.5f, 0.1f, 1.0e7f }) {
        const Vec3 original{ v, -v, v * 0.5f };
        CHECK_EQ(to_float(to_double(original)), original);
    }
}

D1_TEST(dmat4_places_its_translation_exactly) {
    const DMat4 m = dmat4_trs(far_away, quat_from_euler(0.3f, 0.8f, -0.2f), Vec3{2, 2, 2});
    CHECK_NEARLY_EQ(transform_point(m, DVec3{}), far_away, 1e-6);
    CHECK_EQ(transform_point(dmat4_identity, DVec3{1, 2, 3}), (DVec3{1, 2, 3}));
    CHECK_EQ(transform_point(dmat4_translation(DVec3{1, 2, 3}), DVec3{}), (DVec3{1, 2, 3}));
    // A direction ignores the translation here too.
    CHECK_EQ(transform_direction(dmat4_translation(DVec3{1, 2, 3}), DVec3{1, 0, 0}),
             (DVec3{1, 0, 0}));
}

D1_TEST(dmat4_composition_matches_applying_in_turn) {
    const DMat4 a = dmat4_trs(far_away, quat_from_euler(0.3f, 0.8f, -0.2f), Vec3{2, 2, 2});
    const DMat4 b = dmat4_trs({1, 2, 3}, quat_from_axis_y(0.5f), Vec3{1, 1, 1});
    CHECK_NEARLY_EQ(transform_point(a * b, DVec3{1, 1, 1}),
                    transform_point(a, transform_point(b, DVec3{1, 1, 1})), 1e-6);
}

D1_TEST(dmat4_rebases_into_a_float_matrix_for_the_gpu) {
    const Quat rotation = quat_from_euler(0.3f, 0.8f, -0.2f);
    const DMat4 m = dmat4_trs(far_away, rotation, Vec3{2, 2, 2});

    // Rebased around its own position, the object sits at the origin — small
    // numbers, which is exactly what the float pipeline needs.
    const Mat4 local = to_local_matrix(m, far_away);
    CHECK_NEARLY_EQ(transform_point(local, Vec3{}), (Vec3{}), 1e-5f);
    // Rotation and scale come through untouched; only the position was big.
    CHECK_NEARLY_EQ(local, mat4_trs({0, 0, 0}, rotation, Vec3{2, 2, 2}), 1e-4f);

    // Rebased around a different origin, the offset appears as an ordinary
    // small translation.
    const DVec3 elsewhere = far_away - DVec3{100, 0, 0};
    CHECK_NEARLY_EQ(transform_point(to_local_matrix(m, elsewhere), Vec3{}),
                    (Vec3{100, 0, 0}), 1e-3f);
}
