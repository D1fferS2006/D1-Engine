// tests/gfx/material_test.cpp
//
// apply() needs a GL context; storing the values does not, and storing them is
// where the mistakes would be. Two behaviours matter enough to pin down:
// setting a name twice must replace rather than accumulate — a material whose
// values are updated every frame would otherwise grow without limit — and a
// matrix must come back out in the same order it went in, because a transposed
// Mat4 renders a scene that is wrong in a way no error message describes.

#include "d1/gfx/material.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "tests/test.h"

#include <cstddef>

D1_TEST(material_stores_each_kind_of_value) {
    d1::gfx::Material material;

    material.set("u_count", 7);
    material.set("u_scale", 2.5f);
    material.set("u_offset", d1::Vec2{ 1.0f, 2.0f });
    material.set("u_tint", d1::Vec3{ 0.25f, 0.5f, 0.75f });

    REQUIRE_EQ(material.values().size(), size_t(4));

    CHECK(material.values()[0].kind == d1::gfx::MaterialValue::Kind::Int);
    CHECK_EQ(material.values()[0].integer, 7);

    CHECK(material.values()[1].kind == d1::gfx::MaterialValue::Kind::Float);
    CHECK_NEAR(material.values()[1].floats[0], 2.5f, 1e-6);

    CHECK(material.values()[2].kind == d1::gfx::MaterialValue::Kind::Vec2);
    CHECK_NEAR(material.values()[2].floats[1], 2.0f, 1e-6);

    CHECK(material.values()[3].kind == d1::gfx::MaterialValue::Kind::Vec3);
    CHECK_NEAR(material.values()[3].floats[2], 0.75f, 1e-6);

    // The order values were added in is kept, so a material's list reads like
    // the shader's uniforms rather than in whatever order a container chose.
    CHECK_EQ(material.values()[0].name, std::string("u_count"));
    CHECK_EQ(material.values()[3].name, std::string("u_tint"));
}

D1_TEST(setting_a_name_twice_replaces_it) {
    d1::gfx::Material material;

    material.set("u_tint", d1::Vec3{ 1.0f, 0.0f, 0.0f });
    material.set("u_tint", d1::Vec3{ 0.0f, 1.0f, 0.0f });
    material.set("u_tint", d1::Vec3{ 0.0f, 0.0f, 1.0f });

    // Three sets, one entry — otherwise a material updated every frame grows
    // by one entry a frame forever.
    REQUIRE_EQ(material.values().size(), size_t(1));
    CHECK_NEAR(material.values()[0].floats[2], 1.0f, 1e-6);
}

D1_TEST(a_name_can_change_type) {
    d1::gfx::Material material;

    material.set("u_thing", 3);
    REQUIRE_EQ(material.values().size(), size_t(1));
    CHECK(material.values()[0].kind == d1::gfx::MaterialValue::Kind::Int);

    material.set("u_thing", d1::Vec4{ 1.0f, 2.0f, 3.0f, 4.0f });
    REQUIRE_EQ(material.values().size(), size_t(1));
    CHECK(material.values()[0].kind == d1::gfx::MaterialValue::Kind::Vec4);
    CHECK_NEAR(material.values()[0].floats[3], 4.0f, 1e-6);
}

D1_TEST(a_matrix_survives_the_round_trip_in_order) {
    // Every element distinct, so a transpose or a shifted column cannot pass.
    d1::Mat4 m;
    for (int i = 0; i < 16; ++i) data(m)[i] = static_cast<float>(i) + 0.5f;

    d1::gfx::Material material;
    material.set("u_mvp", m);

    REQUIRE_EQ(material.values().size(), size_t(1));
    REQUIRE(material.values()[0].kind == d1::gfx::MaterialValue::Kind::Mat4);

    for (int i = 0; i < 16; ++i) {
        CHECK_NEAR(material.values()[0].floats[i], data(m)[i], 1e-6);
    }
}

D1_TEST(a_mat3_uses_nine_floats_and_leaves_the_rest_alone) {
    d1::Mat3 m;
    for (int i = 0; i < 9; ++i) data(m)[i] = static_cast<float>(i) + 1.0f;

    d1::gfx::Material material;
    material.set("u_normal", m);

    REQUIRE_EQ(material.values().size(), size_t(1));
    for (int i = 0; i < 9; ++i) {
        CHECK_NEAR(material.values()[0].floats[i], data(m)[i], 1e-6);
    }
    // The storage is sized for a Mat4; the unused tail stays as it started.
    CHECK_NEAR(material.values()[0].floats[9], 0.0f, 1e-6);
}

D1_TEST(texture_units_are_handed_out_in_order) {
    d1::gfx::Material material;

    // The pointers are never dereferenced here — only the bookkeeping is under
    // test, and binding one needs a GL context.
    const d1::gfx::Texture2D* a = reinterpret_cast<const d1::gfx::Texture2D*>(0x10);
    const d1::gfx::Texture2D* b = reinterpret_cast<const d1::gfx::Texture2D*>(0x20);
    const d1::gfx::Texture2D* c = reinterpret_cast<const d1::gfx::Texture2D*>(0x30);

    material.set_texture("u_albedo", a);
    material.set_texture("u_normal", b);
    material.set_texture("u_rough", c);

    REQUIRE_EQ(material.textures().size(), size_t(3));
    CHECK_EQ(material.textures()[0].unit, 0u);
    CHECK_EQ(material.textures()[1].unit, 1u);
    CHECK_EQ(material.textures()[2].unit, 2u);
}

D1_TEST(replacing_a_texture_keeps_its_unit) {
    d1::gfx::Material material;

    const d1::gfx::Texture2D* a = reinterpret_cast<const d1::gfx::Texture2D*>(0x10);
    const d1::gfx::Texture2D* b = reinterpret_cast<const d1::gfx::Texture2D*>(0x20);
    const d1::gfx::Texture2D* replacement = reinterpret_cast<const d1::gfx::Texture2D*>(0x99);

    material.set_texture("u_albedo", a);
    material.set_texture("u_normal", b);
    material.set_texture("u_albedo", replacement);

    // Two entries, not three, and u_normal has not been renumbered — swapping
    // one texture must not move the units the others are bound to.
    REQUIRE_EQ(material.textures().size(), size_t(2));
    CHECK_EQ(material.textures()[0].unit, 0u);
    CHECK(material.textures()[0].texture == replacement);
    CHECK_EQ(material.textures()[1].unit, 1u);
}

D1_TEST(a_material_starts_with_the_opaque_render_state) {
    const d1::gfx::Material material;
    CHECK(material.state.depth_test == d1::gfx::DepthTest::Greater);
    CHECK(material.state.cull == d1::gfx::CullMode::Back);
    CHECK(material.shader() == nullptr);
}
