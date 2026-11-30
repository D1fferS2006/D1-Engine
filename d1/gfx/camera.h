// d1/gfx/camera.h
//
// What it does: a point of view. Where the camera is, which way it faces, and
// what lens it looks through — kept together, so that "what does this scene
// look like from here" is one object rather than four loose values that have
// to agree.
//
// Why it exists: the matrices were already in math/mat.h, and examples/06_input
// shows what using them directly costs. It rebuilt a view matrix from two
// angles, rebuilt a projection every frame from an aspect ratio it recomputed
// itself, and had nowhere to put the question "is this cube even on screen".
// Every one of those is the same work, done again, slightly differently, in
// every example that wants to look at something. A camera is that work, done
// once, with the four things a game actually asks of it attached:
//
//     the matrices          to draw with
//     the frustum           to decide what not to draw
//     world -> screen       to put a health bar over someone's head
//     screen -> world       to find out what the cursor is pointing at
//
// The last two are the reason this is a class and not a struct of matrices.
// Both are easy to get subtly wrong and impossible to notice until something
// is off by a few pixels at the edge of the screen.
//
// **Both projections are reversed-Z.** Perspective gets it from math/mat.h's
// perspective(), which is reversed with the far plane at infinity. Orthographic
// gets it here, by handing ortho() its near and far the other way round — that
// is the documented way to reverse it, and it matters because the depth buffer
// is configured once, globally, by gfx/depth.h. A camera that quietly used the
// conventional convention would render inside out with no error at all. So
// neither mode is optional about this and neither is exposed as a choice.
//
// **Screen coordinates are pixels from the top-left**, which is what
// platform/Input reports for the mouse, what the window measures itself in, and
// what every UI system in the engine will use. No call site should ever have to
// flip a Y, so the flip lives here, once.
//
// **A point behind the camera cannot be put on screen, and saying so is the
// whole job of world_to_screen's return value.** Projecting divides by w, and w
// is negative behind the eye — so a point behind you divides to coordinates
// that land *inside* the screen, mirrored through the centre. There is no error
// and nothing looks wrong until a marker for something behind the player floats
// serenely over the middle of the view. Every use of world_to_screen must check
// what it returns.
//
// How it connects: it is pure maths and touches no OpenGL, so it tests without
// a window and a headless tool can use it. It lives in gfx/ rather than math/
// because it owns a *lens* and a viewport, which are rendering ideas, and
// because that is where a future Renderer will look for it. CameraController
// comes next and drives one of these from input; a camera does not read a
// keyboard, and a controller does not know what a projection matrix is.

#pragma once

#include "d1/math/mat.h"
#include "d1/math/quat.h"
#include "d1/math/shapes.h"
#include "d1/math/vec.h"

namespace d1::gfx {

enum class Projection {
    Perspective,    // things shrink with distance; what a 3D game looks through
    Orthographic,   // they do not; what 2D, isometric games and shadow maps use
};

class Camera {
public:
    // A camera at the origin looking down -Z through a 60 degree lens, sized
    // for a 1280x720 window. Every one of those is meant to be overwritten;
    // the point of the defaults is that a freshly built Camera already
    // produces usable matrices rather than a division by zero.
    Camera();

    // ------------------------------------------------------------- placement

    void set_position(Vec3 position);
    void set_orientation(Quat orientation);

    // Points the camera at something. `up` is a hint for which way is up in the
    // result, not a guarantee — looking straight down, no orientation can
    // honour it, and quat_look_rotation picks a sensible fallback instead of
    // producing a degenerate rotation.
    void look_at(Vec3 target, Vec3 up = axis::up);

    Vec3 position() const { return position_; }
    Quat orientation() const { return orientation_; }

    // The camera's own axes in world space. `forward` is where it is looking,
    // and it is -Z in the engine's convention, not +Z.
    Vec3 forward() const { return forward_of(orientation_); }
    Vec3 right() const { return right_of(orientation_); }
    Vec3 up() const { return up_of(orientation_); }

    // ------------------------------------------------------------------ lens

    // `fov_y` is the *vertical* field of view in radians — 60 degrees is a
    // common choice, and vertical is the one that stays put when the window is
    // resized. `near_plane` is the closest a thing can be and still be drawn,
    // and it is the only number here that costs depth precision, so keep it as
    // large as the game can stand: 0.1 rather than 0.001.
    void set_perspective(float fov_y, float near_plane = 0.1f);

    // `half_height` is how much of the world fits between the centre of the
    // screen and its top edge, in world units. The width follows from the
    // aspect ratio, so resizing a window shows more of the world rather than
    // stretching what is already there. Unlike perspective, this one needs a
    // real far plane: with no perspective divide there is nothing to map
    // infinity onto.
    void set_orthographic(float half_height, float near_plane, float far_plane);

    void set_fov_y(float fov_y);
    void set_near_plane(float near_plane);
    void set_far_plane(float far_plane);          // orthographic only
    void set_half_height(float half_height);      // orthographic only

    Projection projection_mode() const { return mode_; }
    float fov_y() const { return fov_y_; }
    float near_plane() const { return near_; }
    float half_height() const { return half_height_; }

    // Infinity in perspective mode, and that is the literal truth rather than a
    // placeholder — the projection has no far plane, so nothing is ever too
    // distant to draw.
    float far_plane() const;

    // -------------------------------------------------------------- viewport

    // The size of what is being drawn into, in pixels. Both are clamped to at
    // least 1: a minimised window reports a height of zero, which is a normal
    // thing for a window to do and a division by zero for everyone downstream.
    void set_viewport(int width, int height);

    int viewport_width() const { return viewport_width_; }
    int viewport_height() const { return viewport_height_; }
    float aspect() const;

    // -------------------------------------------------------------- matrices
    //
    // These are rebuilt when something changes rather than when they are read,
    // so reading one — which happens once per object drawn — is a plain member
    // access with no branch. A setter costs three matrices and an inverse, and
    // gets called a handful of times a frame.

    const Mat4& view() const { return view_; }
    const Mat4& projection() const { return projection_; }
    const Mat4& view_projection() const { return view_projection_; }

    // The inverse is kept because screen_to_world needs it and a 4x4 inverse is
    // not something to compute per pixel of mouse movement.
    const Mat4& inverse_view_projection() const { return inverse_view_projection_; }

    // The six planes bounding what this camera can see, for culling. Cheap, but
    // not free — pull it out once per frame and pass it around, rather than
    // calling this inside the loop over the scene.
    Frustum frustum() const { return frustum_from_matrix(view_projection_); }

    // ------------------------------------------------------- screen and world

    // Where on screen a world-space point appears.
    //
    // `out` is pixels from the top-left in x and y, and reversed-Z depth in z —
    // 1 at the near plane, falling toward 0 with distance. That depth is
    // directly comparable between two points: the larger one is nearer.
    //
    // **Returns false when the point is behind the camera**, and leaves `out`
    // untouched. See the note at the top of this file; this return value is not
    // optional to check.
    bool world_to_screen(Vec3 world, Vec3& out) const;

    // The world-space point under a pixel, at a given reversed-Z depth.
    // Depth 1 is the near plane, which is what picking wants.
    //
    // In perspective mode depth 0 is infinitely far away and unprojecting it is
    // a division by zero, so it is clamped away from exactly zero. Use
    // ray_from_screen for "what is under the cursor" rather than unprojecting
    // some arbitrary depth and hoping it was far enough.
    Vec3 screen_to_world(Vec2 screen, float depth) const;

    // The ray under a pixel: where everything that could be clicked on lives.
    // Hand it to raycast() from math/intersect.h.
    //
    // It starts on the near plane rather than at the camera, because that is
    // where being visible starts — a click cannot select something closer than
    // the camera can draw. In perspective every such ray fans out from the eye;
    // in orthographic they are all parallel and it is the origins that differ.
    Ray ray_from_screen(Vec2 screen) const;

private:
    void rebuild();

    Vec3 position_{ 0.0f, 0.0f, 0.0f };
    Quat orientation_ = quat_identity;

    Projection mode_ = Projection::Perspective;
    float fov_y_       = 1.0471976f;   // 60 degrees
    float near_        = 0.1f;
    float far_         = 1000.0f;      // orthographic only
    float half_height_ = 5.0f;         // orthographic only

    int viewport_width_  = 1280;
    int viewport_height_ = 720;

    Mat4 view_{};
    Mat4 projection_{};
    Mat4 view_projection_{};
    Mat4 inverse_view_projection_{};
};

}  // namespace d1::gfx
