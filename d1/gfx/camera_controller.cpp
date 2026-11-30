#include "d1/gfx/camera_controller.h"

#include "d1/math/noise.h"

#include <cmath>

namespace d1::gfx {
namespace {

// A move vector longer than 1 is shortened to 1, and a shorter one is left
// alone. Shortening rather than normalizing is the whole point: normalizing
// would push a stick held gently up to full speed, so walking slowly would be
// impossible on a gamepad. Without the shortening, holding forward and strafe
// together travels 1.41 times as fast as either alone, which is the oldest bug
// in first-person movement.
Vec2 limit(Vec2 move) {
    const float len = length(move);
    return len > 1.0f ? move / len : move;
}

}  // namespace

// ---------------------------------------------------------------- look angles

void LookAngles::turn(const CameraInput& input, float dt) {
    // Pixels are a distance already moved, so they are not scaled by dt. A
    // stick is a rate held down, so it is. Multiplying the mouse by dt as well
    // is a common mistake and makes aiming depend on the frame rate.
    yaw -= input.look_pixels.x * mouse_sensitivity;
    pitch -= input.look_pixels.y * mouse_sensitivity;

    yaw -= input.look_rate.x * stick_speed * dt;
    pitch += input.look_rate.y * stick_speed * dt;

    pitch = clamp(pitch, pitch_min, pitch_max);
}

Quat LookAngles::orientation() const {
    // Yaw about the world's up, then pitch about the camera's own right. In
    // that order: the other way round tilts the horizon.
    return quat_from_axis_y(yaw) * quat_from_axis_x(pitch);
}

Vec3 LookAngles::forward() const {
    return forward_of(orientation());
}

Vec3 LookAngles::right() const {
    return right_of(orientation());
}

Vec3 LookAngles::ground_forward() const {
    return { -std::sin(yaw), 0.0f, -std::cos(yaw) };
}

// ------------------------------------------------------------------- fly

void FlyController::update(Camera& camera, const CameraInput& input, float dt) {
    look.turn(input, dt);

    const Vec2  move     = limit(input.move);
    const float distance = speed * (input.sprint ? sprint_multiplier : 1.0f) * dt;

    // Forward is where the camera is *looking*, so flying while pitched up
    // climbs. That is the difference between this and walking.
    position = position + look.right() * (move.x * distance) +
               look.forward() * (move.y * distance) + axis::up * (input.lift * distance);

    camera.set_position(position);
    camera.set_orientation(look.orientation());
}

// ----------------------------------------------------------- first person

void FirstPersonController::update(Camera& camera, const CameraInput& input, float dt) {
    look.turn(input, dt);

    const Vec2  move     = limit(input.move);
    const float distance = speed * (input.sprint ? sprint_multiplier : 1.0f) * dt;

    // The one line that separates walking from flying: movement is flat, so
    // looking at the sky and holding forward still walks forward. `lift` is
    // ignored entirely — feet leave the ground because something else moved
    // them, not because the camera felt like it.
    position = position + look.right() * (move.x * distance) +
               look.ground_forward() * (move.y * distance);

    camera.set_position(position + axis::up * eye_height);
    camera.set_orientation(look.orientation());
}

// ------------------------------------------------------------------ orbit

void OrbitController::update(Camera& camera, const CameraInput& input, float dt) {
    look.turn(input, dt);

    // Held zoom is a rate and is scaled by dt; wheel notches already happened
    // and are not. Both are added up as e-folds and applied as one multiply,
    // which makes holding the key frame-rate independent for free.
    const float e_folds = input.zoom_rate * zoom_speed * dt + input.zoom_steps * zoom_per_step;
    distance            = clamp(distance * std::exp(e_folds), min_distance, max_distance);

    // Where the camera looks decides where it sits: walk backwards from the
    // target along the view direction. The distance is then exactly `distance`
    // and the target is exactly centred, at every angle, with no spherical
    // coordinates to get a sign wrong in.
    const Quat orientation = look.orientation();
    camera.set_position(target - forward_of(orientation) * distance);
    camera.set_orientation(orientation);
}

// ---------------------------------------------------------------- follow

void FollowController::snap() {
    aim = target + target_offset;
}

void FollowController::update(Camera& camera, const CameraInput& input, float dt) {
    look.turn(input, dt);

    const float e_folds = input.zoom_rate * zoom_speed * dt + input.zoom_steps * zoom_per_step;
    distance            = clamp(distance * std::exp(e_folds), min_distance, max_distance);

    // The lag lives here, in what the camera is aiming at, rather than in where
    // it ends up. Easing the aim keeps the distance exactly right and the
    // target exactly centred — easing the position instead would let both
    // wander whenever the target moved.
    aim = damp(aim, target + target_offset, half_life, dt);

    const Quat orientation = look.orientation();
    camera.set_position(aim - forward_of(orientation) * distance);
    camera.set_orientation(orientation);
}

// ------------------------------------------------------------- follow 2D

void Follow2DController::snap() {
    position = target;
}

void Follow2DController::update(Camera& camera, float dt) {
    // How far outside the box the target has gone, per axis. Inside it this is
    // zero and the camera does not move at all, which is the whole feature.
    const auto overshoot = [](float centre, float t, float half) {
        const float offset = t - centre;
        if (offset > half) return offset - half;
        if (offset < -half) return offset + half;
        return 0.0f;
    };

    const Vec2 wanted{ position.x + overshoot(position.x, target.x, deadzone.x),
                       position.y + overshoot(position.y, target.y, deadzone.y) };

    position = damp(position, wanted, half_life, dt);

    camera.set_position({ position.x, position.y, z_distance });
    camera.set_orientation(quat_identity);   // looking down -Z at the plane
}

// ---------------------------------------------------------- screen shake

void ScreenShake::add(float amount) {
    trauma = clamp(trauma + amount, 0.0f, 1.0f);
}

void ScreenShake::update(float dt) {
    time += dt;
    trauma = clamp(trauma - decay_per_second * dt, 0.0f, 1.0f);
}

void ScreenShake::apply(Camera& camera) const {
    if (trauma <= 0.0f) return;

    // Squared, so a small knock stays small. See the note in the header.
    const float strength = trauma * trauma;
    const float along    = time * frequency;

    // A different seed per axis, or all three would move together and the
    // shake would be a straight line rather than a rattle.
    const float sway = simplex_2d({ along, 0.0f }, 1u);
    const float bob  = simplex_2d({ along, 0.0f }, 2u);
    const float roll = simplex_2d({ along, 0.0f }, 3u);

    const Quat orientation = camera.orientation();

    // Sideways and up relative to the *camera*, so a shake looks the same
    // wherever it happens to be pointing.
    camera.set_position(camera.position() +
                        right_of(orientation) * (sway * max_offset * strength) +
                        up_of(orientation) * (bob * max_offset * strength));

    // Rolling about the view axis is what sells it as a knock to the camera
    // rather than a nudge to the world.
    camera.set_orientation(
        quat_from_axis_angle(forward_of(orientation), roll * max_roll * strength) * orientation);
}

}  // namespace d1::gfx
