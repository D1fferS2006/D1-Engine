// tests/gfx/render_state_test.cpp
//
// apply() needs a GL context and is verified by looking at examples/05_texture.
// What is worth pinning down here is the *intent* of the two presets, because
// each of them encodes a decision that is easy to undo by accident and hard to
// notice afterwards — transparent geometry that writes depth hides the
// transparent geometry behind it, and the result looks like a sorting bug.

#include "d1/gfx/render_state.h"
#include "tests/test.h"

D1_TEST(the_default_render_state_is_the_engines_normal_case) {
    const d1::gfx::RenderState state;

    // Greater, not Less: reversed-Z puts nearer things at larger depth values.
    CHECK(state.depth_test == d1::gfx::DepthTest::Greater);
    CHECK(state.depth_write);
    CHECK(state.cull == d1::gfx::CullMode::Back);
    CHECK(state.front_face == d1::gfx::Winding::CounterClockwise);
    CHECK(state.blend == d1::gfx::BlendMode::None);
    CHECK(!state.scissor);
}

D1_TEST(opaque_state_is_the_default) {
    const d1::gfx::RenderState opaque;
    const d1::gfx::RenderState named = d1::gfx::opaque_state();

    CHECK(named.depth_test == opaque.depth_test);
    CHECK_EQ(named.depth_write, opaque.depth_write);
    CHECK(named.cull == opaque.cull);
    CHECK(named.blend == opaque.blend);
}

D1_TEST(transparent_state_tests_depth_without_writing_it) {
    const d1::gfx::RenderState state = d1::gfx::transparent_state();

    // Tested, so opaque geometry in front still hides it.
    CHECK(state.depth_test == d1::gfx::DepthTest::Greater);

    // Not written, so two transparent surfaces do not hide each other.
    CHECK(!state.depth_write);

    // Not culled: a transparent surface is usually something you can see both
    // sides of — glass, a leaf, a particle.
    CHECK(state.cull == d1::gfx::CullMode::None);

    CHECK(state.blend == d1::gfx::BlendMode::Alpha);
}
