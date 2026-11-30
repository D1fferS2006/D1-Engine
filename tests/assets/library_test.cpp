// tests/assets/library_test.cpp
//
// Almost all of library.cpp is five load functions calling five constructors
// that are each tested where they live, and none of them can run without a
// window. What is left is one decision with a right answer, so that is what is
// here.

#include "d1/assets/library.h"
#include "tests/test.h"

using d1::assets::texture_format_for;
using d1::gfx::TextureFormat;

// Four channels are RGBA8 and **not** SRGB8A8, which is the decision rather
// than the obvious reading of gfx/texture.h's own comment. Nothing in this
// engine encodes back to sRGB on the way out — no shader does it and nothing
// calls glEnable(GL_FRAMEBUFFER_SRGB) — so a texture that converted to linear
// when read would display every midtone too dark. The day a 3D renderer sets
// up a linear pipeline, this is the line that has to change with it.
//
// Three has no format at all, which is not an omission: there is no
// three-channel format in gfx/texture.h, because a GPU pads one to four
// anyway. Decoding to four is what would have happened a level down.
D1_TEST(library_texture_formats_match_the_pipeline_that_exists) {
    REQUIRE(texture_format_for(4).has_value());
    CHECK(*texture_format_for(4) == TextureFormat::RGBA8);
    CHECK(!(*texture_format_for(4) == TextureFormat::SRGB8A8));

    REQUIRE(texture_format_for(1).has_value());
    CHECK(*texture_format_for(1) == TextureFormat::R8);
    REQUIRE(texture_format_for(2).has_value());
    CHECK(*texture_format_for(2) == TextureFormat::RG8);

    CHECK(!texture_format_for(3).has_value());
    CHECK(!texture_format_for(0).has_value());
    CHECK(!texture_format_for(-1).has_value());
    CHECK(!texture_format_for(5).has_value());
}
