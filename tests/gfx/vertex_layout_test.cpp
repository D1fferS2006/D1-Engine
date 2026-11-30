// tests/gfx/vertex_layout_test.cpp
//
// VertexLayout works out where each attribute sits by adding up the sizes of
// the ones before it. That is only the truth if the compiler laid the vertex
// struct out the same way — so these tests check the computed offsets against
// `offsetof` on real structs rather than against numbers written down here.
// If the two ever disagree, the GPU reads the wrong bytes and nothing reports
// an error; the geometry just comes out wrong.
//
// No OpenGL context is involved. Everything here is arithmetic.

#include "d1/gfx/vertex_array.h"
#include "d1/math/vec.h"
#include "tests/test.h"

#include <cstddef>
#include <cstdint>

namespace {

struct PosColour {
    d1::Vec3     position;
    std::uint8_t colour[4];
};

struct PosUv {
    d1::Vec3 position;
    d1::Vec2 uv;
};

struct Full {
    d1::Vec3     position;
    d1::Vec3     normal;
    d1::Vec2     uv;
    std::uint8_t tint[4];
};

}  // namespace

D1_TEST(vertex_layout_matches_a_position_and_colour_struct) {
    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::UByte4Norm);

    REQUIRE_EQ(layout.attributes.size(), size_t(2));
    CHECK_EQ(layout.attributes[0].offset, offsetof(PosColour, position));
    CHECK_EQ(layout.attributes[1].offset, offsetof(PosColour, colour));
    CHECK_EQ(layout.stride, sizeof(PosColour));
}

D1_TEST(vertex_layout_matches_a_position_and_uv_struct) {
    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);

    REQUIRE_EQ(layout.attributes.size(), size_t(2));
    CHECK_EQ(layout.attributes[1].offset, offsetof(PosUv, uv));
    CHECK_EQ(layout.stride, sizeof(PosUv));
}

D1_TEST(vertex_layout_matches_a_four_attribute_struct) {
    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3)
          .add(1, d1::gfx::AttribType::Vec3)
          .add(2, d1::gfx::AttribType::Vec2)
          .add(3, d1::gfx::AttribType::UByte4Norm);

    REQUIRE_EQ(layout.attributes.size(), size_t(4));
    CHECK_EQ(layout.attributes[0].offset, offsetof(Full, position));
    CHECK_EQ(layout.attributes[1].offset, offsetof(Full, normal));
    CHECK_EQ(layout.attributes[2].offset, offsetof(Full, uv));
    CHECK_EQ(layout.attributes[3].offset, offsetof(Full, tint));
    CHECK_EQ(layout.stride, sizeof(Full));
}

D1_TEST(vertex_layout_keeps_the_locations_it_was_given) {
    // Locations do not have to be consecutive or in order — they are whatever
    // the shader's layout(location = N) says, and nothing renumbers them.
    d1::gfx::VertexLayout layout;
    layout.add(3, d1::gfx::AttribType::Vec3).add(0, d1::gfx::AttribType::Vec2);

    REQUIRE_EQ(layout.attributes.size(), size_t(2));
    CHECK_EQ(layout.attributes[0].location, 3);
    CHECK_EQ(layout.attributes[1].location, 0);

    // The offsets still follow the order they were added in, not the locations.
    CHECK_EQ(layout.attributes[0].offset, size_t(0));
    CHECK_EQ(layout.attributes[1].offset, size_t(12));
}

D1_TEST(vertex_layout_starts_empty) {
    const d1::gfx::VertexLayout layout;
    CHECK_EQ(layout.stride, size_t(0));
    CHECK(layout.attributes.empty());
}

D1_TEST(attribute_sizes_match_the_types_they_mirror) {
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::Float), sizeof(float));
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::Vec2), sizeof(d1::Vec2));
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::Vec3), sizeof(d1::Vec3));
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::Vec4), sizeof(d1::Vec4));
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::Int), sizeof(std::int32_t));
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::IVec4), 4 * sizeof(std::int32_t));

    // Four bytes, not four floats — that is the whole point of the type.
    CHECK_EQ(d1::gfx::attribute_size(d1::gfx::AttribType::UByte4Norm), size_t(4));
}

D1_TEST(index_sizes_are_two_and_four_bytes) {
    CHECK_EQ(d1::gfx::index_size(d1::gfx::IndexType::U16), sizeof(std::uint16_t));
    CHECK_EQ(d1::gfx::index_size(d1::gfx::IndexType::U32), sizeof(std::uint32_t));
}
