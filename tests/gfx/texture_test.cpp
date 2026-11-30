// tests/gfx/texture_test.cpp
//
// The parts of a texture with a right answer, which is not many: creating one
// needs a GL context and is verified by looking at examples/05_texture. The
// mip level count is arithmetic, and it is arithmetic OpenGL also does — get it
// wrong and glTextureStorage2D either wastes memory or leaves levels the
// sampler expects unallocated, which reads as black at a distance.
//
// The rule it has to match: floor(log2(max(width, height))) + 1, checked here
// against sizes worked out by hand rather than by re-implementing the formula.

#include "d1/gfx/texture.h"
#include "tests/test.h"

D1_TEST(mip_levels_counts_down_to_one_by_one_pixel) {
    CHECK_EQ(d1::gfx::mip_levels(1, 1), 1);      // already as small as it gets
    CHECK_EQ(d1::gfx::mip_levels(2, 2), 2);      // 2, 1
    CHECK_EQ(d1::gfx::mip_levels(4, 4), 3);      // 4, 2, 1
    CHECK_EQ(d1::gfx::mip_levels(256, 256), 9);  // 256 down to 1
    CHECK_EQ(d1::gfx::mip_levels(4096, 4096), 13);
}

D1_TEST(mip_levels_follows_the_longer_side) {
    // A long thin texture keeps halving after the short side hits 1 — the
    // levels become 1024x1, 512x1, and so on.
    CHECK_EQ(d1::gfx::mip_levels(1024, 1), 11);
    CHECK_EQ(d1::gfx::mip_levels(1, 1024), 11);
    CHECK_EQ(d1::gfx::mip_levels(64, 8), 7);
}

D1_TEST(mip_levels_rounds_down_on_sizes_that_are_not_powers_of_two) {
    // 5 -> 2 -> 1 is three levels, not four: the chain stops at 1, and a size
    // of 3 halves to 1 rather than to 1.5.
    CHECK_EQ(d1::gfx::mip_levels(5, 3), 3);
    CHECK_EQ(d1::gfx::mip_levels(3, 3), 2);
    CHECK_EQ(d1::gfx::mip_levels(100, 100), 7);
    CHECK_EQ(d1::gfx::mip_levels(1023, 1023), 10);
    CHECK_EQ(d1::gfx::mip_levels(1025, 1025), 11);
}

D1_TEST(depth_formats_are_told_apart_from_colour_ones) {
    // Framebuffer uses this to refuse a colour format where a depth attachment
    // belongs, which the driver would otherwise report as a framebuffer that
    // is merely "incomplete".
    CHECK(d1::gfx::is_depth_format(d1::gfx::TextureFormat::Depth16));
    CHECK(d1::gfx::is_depth_format(d1::gfx::TextureFormat::Depth24));
    CHECK(d1::gfx::is_depth_format(d1::gfx::TextureFormat::Depth32F));

    CHECK(!d1::gfx::is_depth_format(d1::gfx::TextureFormat::R8));
    CHECK(!d1::gfx::is_depth_format(d1::gfx::TextureFormat::RGBA8));
    CHECK(!d1::gfx::is_depth_format(d1::gfx::TextureFormat::SRGB8A8));
    CHECK(!d1::gfx::is_depth_format(d1::gfx::TextureFormat::R32F));
    CHECK(!d1::gfx::is_depth_format(d1::gfx::TextureFormat::RGBA32F));
}
