#include "d1/gfx/render_state.h"

#include <glad/gl.h>

namespace d1::gfx {
namespace {

GLenum gl_depth_func(DepthTest test) {
    switch (test) {
        case DepthTest::Off:          return GL_ALWAYS;
        case DepthTest::Less:         return GL_LESS;
        case DepthTest::LessEqual:    return GL_LEQUAL;
        case DepthTest::Greater:      return GL_GREATER;
        case DepthTest::GreaterEqual: return GL_GEQUAL;
        case DepthTest::Equal:        return GL_EQUAL;
        case DepthTest::Always:       return GL_ALWAYS;
    }
    return GL_GREATER;
}

}  // namespace

void apply(const RenderState& state) {
    // ---- depth ----
    //
    // Off means off, including writing: OpenGL stops updating the depth buffer
    // entirely when the test is disabled, whatever the depth mask says. Always
    // is the other thing people reach for — it passes every fragment and still
    // writes, which is what a skybox drawn last wants.
    if (state.depth_test == DepthTest::Off) {
        glDisable(GL_DEPTH_TEST);
    } else {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(gl_depth_func(state.depth_test));
    }
    glDepthMask(state.depth_write ? GL_TRUE : GL_FALSE);

    // ---- culling ----
    if (state.cull == CullMode::None) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(state.cull == CullMode::Back ? GL_BACK : GL_FRONT);
    }
    glFrontFace(state.front_face == Winding::CounterClockwise ? GL_CCW : GL_CW);

    // ---- blending ----
    switch (state.blend) {
        case BlendMode::None:
            glDisable(GL_BLEND);
            break;
        case BlendMode::Alpha:
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case BlendMode::PremultipliedAlpha:
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case BlendMode::Additive:
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            break;
        case BlendMode::Multiply:
            glEnable(GL_BLEND);
            glBlendFunc(GL_DST_COLOR, GL_ZERO);
            break;
    }

    // ---- scissor ----
    if (state.scissor && state.scissor_width > 0 && state.scissor_height > 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(state.scissor_x, state.scissor_y, state.scissor_width, state.scissor_height);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
}

RenderState opaque_state() { return RenderState{}; }

RenderState transparent_state() {
    RenderState state;
    // Tested but not written: transparent surfaces must not hide each other,
    // and must still be hidden by the opaque geometry in front of them.
    state.depth_write = false;
    state.cull        = CullMode::None;
    state.blend       = BlendMode::Alpha;
    return state;
}

void clear(Vec3 colour) {
    // These two first, or the clear below may do nothing at all. See the note in
    // the header — this is the whole point of the function.
    glDepthMask(GL_TRUE);
    glDisable(GL_SCISSOR_TEST);

    glClearColor(colour.x, colour.y, colour.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

}  // namespace d1::gfx
