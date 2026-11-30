// d1/gfx/render_state.h
//
// What it does: the handful of switches that decide how a draw call turns
// triangles into pixels — whether depth is tested and written, which way round
// a triangle has to face to be drawn at all, and how its colour is combined
// with what is already there.
//
// Why it exists: in OpenGL these are global switches, flipped one at a time by
// calls scattered wherever somebody needed them. That is fine for one draw and
// unmanageable for a frame: a transparent object leaves blending on, the next
// opaque one is drawn blended, and nothing anywhere reports a problem. Gathering
// them into one value that is *applied whole* means a draw call's appearance
// depends on what it asked for rather than on what ran before it.
//
// The defaults are this engine's normal case: depth on and reversed-Z, back
// faces culled, no blending. A draw that wants something else says so, and the
// next one that does not is back to normal because it applied its own state.
//
// How it connects: Material will carry one of these, so "how it is drawn" and
// "what it is drawn with" arrive together. Until then, examples apply it
// directly. The depth *convention* — 0 is far, 1 is near — is set once by
// gfx/depth.h and is not part of per-draw state.

#pragma once

#include "d1/math/vec.h"

namespace d1::gfx {

// Which depth comparison lets a fragment through. Greater is the default
// because reversed-Z puts nearer things at larger depth values; a conventional
// depth buffer would want Less. See gfx/depth.h.
enum class DepthTest {
    Off,           // no testing and no writing, whatever depth_write says
    Less,
    LessEqual,
    Greater,       // the engine's default, under reversed-Z
    GreaterEqual,
    Equal,
    Always,        // always passes, and still writes depth
};

enum class CullMode {
    None,   // draw everything, for flat surfaces with no inside
    Back,   // the default: half a closed mesh's triangles face away
    Front,  // for rendering the inside of something, like a skybox
};

enum class Winding {
    CounterClockwise,  // the convention here, and OpenGL's default
    Clockwise,
};

enum class BlendMode {
    None,               // overwrite whatever is there. Fastest, and the default
    Alpha,              // the usual transparency: src * a + dst * (1 - a)
    PremultipliedAlpha, // the same, for textures whose colour is already multiplied by alpha
    Additive,           // src + dst — fire, sparks, anything that glows
    Multiply,           // src * dst — shadows and stains
};

struct RenderState {
    DepthTest depth_test  = DepthTest::Greater;
    bool      depth_write = true;

    CullMode  cull       = CullMode::Back;
    Winding   front_face = Winding::CounterClockwise;

    BlendMode blend = BlendMode::None;

    // Restricts drawing to a rectangle of the target, in pixels from the
    // bottom-left. Width or height of 0 means the whole target.
    bool scissor        = false;
    int  scissor_x      = 0;
    int  scissor_y      = 0;
    int  scissor_width  = 0;
    int  scissor_height = 0;
};

// Applies every field, unconditionally. It does not track what OpenGL was
// already set to and skip the calls that would not change anything — that is a
// worthwhile optimisation and it belongs in the renderer, which knows the order
// its draws happen in. Here it would be a hidden cache that goes wrong the
// first time something sets state behind its back.
void apply(const RenderState& state);

// The two common cases, so a call site does not have to spell them out.
RenderState opaque_state();       // depth on and written, back faces culled, no blending
RenderState transparent_state();  // depth tested but not written, no culling, alpha blended

// Clears the bound target's colour and depth — and guarantees the two pieces of
// state that decide whether a clear does anything at all.
//
// A clear is not exempt from the state around it. Clearing depth is masked by
// glDepthMask exactly like a draw is, and the whole clear is clipped by the
// scissor rectangle. Ordinary draws leave both behind: anything drawn *over* the
// scene turns depth writing off, and anything drawn into a region leaves a
// scissor set. So a clear spelled out as plain GL calls works perfectly until
// the frame before it changes, and then quietly stops working.
//
// What that looks like is the reason this function exists, because it looks like
// nothing to do with clearing. With depth writing masked, the depth buffer keeps
// the previous frame's distances, and under reversed-Z — where a fragment has to
// be *greater* than what is stored to pass — almost the entire scene then fails
// the depth test. The window goes black while every object is still being
// submitted and every count still reads normal, and OpenGL reports no error.
// That cost an afternoon in examples/07_camera.
//
// So this turns depth writing on and the scissor off before clearing. Neither is
// a loss: every draw applies its own full state anyway.
//
// It deliberately guards only what *draws* disturb. The value depth is cleared
// *to* stays owned by gfx/depth.h — enable_reversed_z() sets it to 0, meaning
// infinitely far, and nothing else in the engine touches it. Setting it here
// too would bake the reversed-Z convention into a second place, and the two
// would eventually disagree.
// Alpha is left at 1. A render target that needs a different one can have an
// overload when something actually needs it.
void clear(Vec3 colour);

}  // namespace d1::gfx
