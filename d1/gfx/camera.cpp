#include "d1/gfx/camera.h"

#include "d1/math/scalar.h"

#include <limits>

namespace d1::gfx {

Camera::Camera() {
    rebuild();
}

// ----------------------------------------------------------------- placement

void Camera::set_position(Vec3 position) {
    position_ = position;
    rebuild();
}

void Camera::set_orientation(Quat orientation) {
    orientation_ = normalize(orientation);
    rebuild();
}

void Camera::look_at(Vec3 target, Vec3 up) {
    orientation_ = quat_look_rotation(target - position_, up);
    rebuild();
}

// ---------------------------------------------------------------------- lens

void Camera::set_perspective(float fov_y, float near_plane) {
    mode_   = Projection::Perspective;
    fov_y_  = fov_y;
    near_   = near_plane;
    rebuild();
}

void Camera::set_orthographic(float half_height, float near_plane, float far_plane) {
    mode_        = Projection::Orthographic;
    half_height_ = half_height;
    near_        = near_plane;
    far_         = far_plane;
    rebuild();
}

void Camera::set_fov_y(float fov_y) {
    fov_y_ = fov_y;
    rebuild();
}

void Camera::set_near_plane(float near_plane) {
    near_ = near_plane;
    rebuild();
}

void Camera::set_far_plane(float far_plane) {
    far_ = far_plane;
    rebuild();
}

void Camera::set_half_height(float half_height) {
    half_height_ = half_height;
    rebuild();
}

float Camera::far_plane() const {
    return mode_ == Projection::Perspective ? std::numeric_limits<float>::infinity() : far_;
}

// ------------------------------------------------------------------ viewport

void Camera::set_viewport(int width, int height) {
    viewport_width_  = width < 1 ? 1 : width;
    viewport_height_ = height < 1 ? 1 : height;
    rebuild();
}

float Camera::aspect() const {
    return static_cast<float>(viewport_width_) / static_cast<float>(viewport_height_);
}

// ------------------------------------------------------------------ matrices

void Camera::rebuild() {
    // The view matrix is the inverse of the camera's own transform. For a
    // rotation plus a translation that inverse is the transposed rotation and a
    // translation by the negated, rotated position — the same form look_at()
    // builds, but from the quaternion, so that roll survives. Going through
    // look_at(position, position + forward) instead would throw roll away,
    // which a cockpit or a shaking camera needs.
    const Vec3 s = right();
    const Vec3 u = up();
    const Vec3 f = forward();

    view_ = mat4_from_columns({ s.x, u.x, -f.x, 0.0f },
                              { s.y, u.y, -f.y, 0.0f },
                              { s.z, u.z, -f.z, 0.0f },
                              { -dot(s, position_), -dot(u, position_), dot(f, position_), 1.0f });

    if (mode_ == Projection::Perspective) {
        projection_ = perspective(fov_y_, aspect(), near_);
    } else {
        const float half_w = half_height_ * aspect();
        // near and far handed over swapped, which is how mat.h's ortho()
        // produces the reversed-Z convention the rest of the engine assumes.
        projection_ = ortho(-half_w, half_w, -half_height_, half_height_, far_, near_);
    }

    view_projection_         = projection_ * view_;
    inverse_view_projection_ = inverse(view_projection_);
}

// ----------------------------------------------------------- screen and world

bool Camera::world_to_screen(Vec3 world, Vec3& out) const {
    const Vec4 clip = view_projection_ * Vec4{ world.x, world.y, world.z, 1.0f };

    // w is the distance in front of the camera, so this is "behind the eye, or
    // exactly on it". Dividing by it anyway would mirror the point through the
    // centre of the screen and report it as perfectly visible.
    if (clip.w <= 0.0f) return false;

    const Vec3 ndc = xyz(clip) * (1.0f / clip.w);

    out.x = (ndc.x + 1.0f) * 0.5f * static_cast<float>(viewport_width_);
    out.y = (1.0f - ndc.y) * 0.5f * static_cast<float>(viewport_height_);
    out.z = ndc.z;
    return true;
}

Vec3 Camera::screen_to_world(Vec2 screen, float depth) const {
    // Exactly zero is the point at infinity under an infinite far plane, and
    // unprojecting it divides by zero. Nudging it is better than asserting:
    // the caller asked for "as far as possible" and this is as far as floating
    // point can express.
    const float safe_depth = max(depth, 1e-7f);

    const Vec4 clip{ 2.0f * screen.x / static_cast<float>(viewport_width_) - 1.0f,
                     1.0f - 2.0f * screen.y / static_cast<float>(viewport_height_),
                     safe_depth, 1.0f };

    const Vec4 world = inverse_view_projection_ * clip;
    return xyz(world) * (1.0f / world.w);
}

Ray Camera::ray_from_screen(Vec2 screen) const {
    const Vec3 origin = screen_to_world(screen, 1.0f);  // on the near plane

    // Orthographic rays are all parallel, so the direction is the camera's and
    // only the origin moves with the cursor. Perspective rays all leave the
    // eye, so the direction is from there to the point on the near plane. Both
    // are exact; unprojecting a second depth and subtracting would give the
    // same answer with a subtraction of two nearby points in the middle of it.
    const Vec3 direction =
        mode_ == Projection::Orthographic ? forward() : normalize(origin - position_);

    return Ray{ origin, direction };
}

}  // namespace d1::gfx
