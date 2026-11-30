// d1/gfx/depth.h
//
// What it does: puts OpenGL into the depth convention this engine uses —
// reversed-Z, with clip-space depth running 0 to 1 instead of -1 to 1.
//
// Why it exists: reversed-Z needs three separate settings to agree, and all
// three fail *silently*. Get the first wrong and the scene is squashed flat;
// get either of the others wrong and it renders inside out, with distant
// things drawn over near ones. There is no error message for any of them, so
// they live together in one function that is called once and cannot be
// half-applied.
//
//     glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)   depth is 0..1, not -1..1
//     glDepthFunc(GL_GREATER)                        bigger depth = closer
//     glClearDepth(0.0)                              clear to "infinitely far"
//
// The convention in one line: **1.0 is the near plane, 0.0 is infinitely far.**
// That has one consequence worth knowing before it bites — geometry written
// directly in clip space, the way a fullscreen quad is, must use z = 1.0. The
// z = 0.0 that every tutorial uses is *behind* the cleared depth buffer here,
// so it passes no depth test and never appears.
//
// What it buys: math/mat.h's perspective() can put the far plane at infinity,
// so a game never picks one and nothing is ever clipped for being too distant.
// The other half of the story is precision — reversed-Z is what lets a scene
// hold things 2 m and 200,000 km away without the distant ones z-fighting —
// and that half needs a *floating-point* depth buffer to show up. A window's
// default depth buffer is fixed-point, where reversing changes nothing either
// way. The engine gets the full benefit when render targets arrive and can ask
// for GL_DEPTH_COMPONENT32F.
//
// How it connects: call it once after a Window exists. Per-draw depth state —
// whether testing and writing are on at all — belongs to render state, not
// here; this is the convention, set once, that the rest of the frame assumes.

#pragma once

namespace d1::gfx {

// False means glClipControl was missing, which means the driver gave us a
// context older than 4.5. Nothing is applied in that case, because a partial
// reversed-Z setup is worse than none: it renders inside out rather than
// merely imprecisely. Failure is logged; success is silent, because this is
// also how a pass that used another convention gets back to this one, and that
// happens every frame.
bool enable_reversed_z();

}  // namespace d1::gfx
