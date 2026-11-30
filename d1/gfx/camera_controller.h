// d1/gfx/camera_controller.h
//
// What it does: the handful of ways a camera is usually moved. A Camera knows
// where it is and what it can see; it has no opinion about how it got there.
// These are the opinions — fly around freely, walk about at eye height, or
// circle something and look at it.
//
// Why it exists: examples/06_input and 07_camera both wrote the same fly camera
// by hand, slightly differently, and both got the same three details wrong at
// first — that strafing must not drift you vertically, that holding forward and
// sideways at once must not be faster than forward alone, and that looking
// straight up must not make the view spin. None of those are about a particular
// game. They are what a camera control is, so they are written once, here.
//
// **Nothing in this file reads a keyboard.** A controller is handed plain
// numbers — how far to move, how far to turn, whether to sprint — in a
// CameraInput, and the game decides where those numbers come from. That is
// worth being deliberate about for three reasons: gfx/ then does not depend on
// platform/ at all, which is architecture rule 1; the same controller works
// from a keyboard, a gamepad, a replay file or a script without knowing the
// difference; and every one of these can be tested with no window and no
// driver, which is why nearly all of them are.
//
// **They drive a Camera rather than owning one.** update() is handed the camera
// and calls set_position and set_orientation on it. A game can therefore run a
// controller, then adjust the result — clamp it out of a wall, add a shake —
// before anything is drawn.
//
// How it connects: includes gfx/camera.h and the maths, and nothing else. The
// two follow cameras and screen shake are the other half of this and arrive
// next; smoothing for them is already in math/scalar.h as damp().

#pragma once

#include "d1/gfx/camera.h"
#include "d1/math/quat.h"
#include "d1/math/scalar.h"
#include "d1/math/vec.h"

namespace d1::gfx {

// What a controller is told each frame. Every field is optional — a controller
// ignores what it has no use for, so a fly camera never looks at `zoom`.
struct CameraInput {
    // Which way to move, each axis -1 to 1. x is strafe (right positive), y is
    // forward. A vector longer than 1 is shortened to 1 so that holding forward
    // and sideways together is not faster than forward alone, while a stick
    // pushed half way stays at half speed.
    Vec2 move{ 0.0f, 0.0f };

    // Straight up and down, -1 to 1. Used by the fly camera and ignored by the
    // walking one, which is exactly the difference between them.
    float lift = 0.0f;

    // Turning comes in two different units, so it arrives as two fields rather
    // than being added up by the caller into something meaningless. A mouse
    // reports how far it moved *this frame* in pixels, and a stick reports how
    // far it is pushed *right now*, which turns you for as long as you hold it.
    Vec2 look_pixels{ 0.0f, 0.0f };
    Vec2 look_rate{ 0.0f, 0.0f };

    // Zoom splits for exactly the same reason turning does, and forgetting it
    // is what made a wheel notch worth 8 cm while holding a key was worth 12
    // metres a second. `zoom_rate` is a key or trigger held down; `zoom_steps`
    // is wheel notches that happened this frame and is **not** scaled by dt.
    // Positive is further away in both.
    float zoom_rate  = 0.0f;
    float zoom_steps = 0.0f;

    bool sprint = false;
};

// ---------------------------------------------------------------- look angles
//
// Yaw and pitch, held as two angles rather than as a rotation. That is not
// laziness — "never look past straight up" is a clamp on a number and an
// awkward special case on a quaternion, and every first-person camera ever
// written stores them this way for that reason.
//
// Shared by all three controllers below, so the clamping and the two input
// units are written once.

struct LookAngles {
    float yaw   = 0.0f;   // 0 looks down -Z, the engine's forward
    float pitch = 0.0f;

    // Negative values invert that axis, which is a real setting players ask for
    // rather than a trick.
    float mouse_sensitivity = 0.0026f;   // radians per pixel of mouse movement
    float stick_speed       = 2.6f;      // radians per second at full push

    // Stopping just short of vertical is deliberate. Pointed exactly along up
    // there is no unique "right" direction, and the view rolls on its own.
    float pitch_min = -1.5533431f;   // -89 degrees
    float pitch_max = 1.5533431f;    // +89 degrees

    void turn(const CameraInput& input, float dt);

    Quat orientation() const;

    Vec3 forward() const;

    // Strafing direction — and it is **already level**, at any pitch, which is
    // why there is no "ground_right" beside ground_forward below. Pitch turns
    // about the right axis itself, so it cannot tilt it. Sidestepping while
    // looking at the sky therefore cannot drift you upward, and that falls out
    // of the rotation order rather than being corrected for anywhere.
    Vec3 right() const;

    // Forward flattened onto the ground — what walking uses. Taken from yaw
    // alone rather than by flattening forward(), which would be a zero vector
    // when looking straight up.
    Vec3 ground_forward() const;
};

// ------------------------------------------------------------------ fly
//
// Free movement in all three dimensions, looking wherever you point. What a
// level editor, a debug camera and a spectator use. Forward means *where you
// are looking*, so flying while pitched up climbs.

struct FlyController {
    Vec3       position{ 0.0f, 0.0f, 0.0f };
    LookAngles look;

    float speed             = 20.0f;   // metres per second
    float sprint_multiplier = 3.0f;

    void update(Camera& camera, const CameraInput& input, float dt);
};

// ---------------------------------------------------------- first person
//
// Walking. The difference from flying is one line and all of the feel:
// movement is flat along the ground, so looking at the sky and holding forward
// walks you forward rather than lifting you off it.
//
// `position` is the feet, and the camera sits `eye_height` above it. Keeping
// the feet as the position is what makes standing on a floor, a staircase or a
// physics body a matter of setting y, rather than of remembering to subtract.

struct FirstPersonController {
    Vec3       position{ 0.0f, 0.0f, 0.0f };   // the feet, not the eyes
    float      eye_height = 1.7f;
    LookAngles look;

    float speed             = 6.0f;    // a brisk walk
    float sprint_multiplier = 1.8f;

    void update(Camera& camera, const CameraInput& input, float dt);
};

// ------------------------------------------------------------------ orbit
//
// Circles a point and always faces it. A model viewer, a strategy camera, a
// character select screen.
//
// The position falls out of the rotation rather than being built from
// trigonometry: take where the camera is looking and walk backwards from the
// target along it. That is exact at every angle — the distance is the distance,
// and the target is always dead centre — and there is no spherical-coordinate
// formula to get a sign wrong in.
//
// Note on feel: with the shared LookAngles, pushing the mouse up looks up,
// which swings the camera *below* what it is orbiting. Many orbit cameras
// prefer the opposite, and a negative `look.mouse_sensitivity` is how to get
// it.

struct OrbitController {
    Vec3       target{ 0.0f, 0.0f, 0.0f };
    LookAngles look;

    float distance     = 10.0f;
    float min_distance = 1.0f;     // never reaches the target and turns inside out
    float max_distance = 500.0f;

    // Zoom multiplies the distance rather than adding to it, so one notch is
    // the same *proportion* wherever you are: 12% closer at 400 m is 45 metres
    // of travel, and at 2 m it is 20 centimetres. Adding a fixed number of
    // metres cannot serve both ends of a 1-to-500 range — a step useful when
    // far away is a jump when close.
    float zoom_speed    = 2.2f;    // e-folds per second with zoom_rate held
    float zoom_per_step = 0.12f;   // e-folds per wheel notch, about 12%

    void update(Camera& camera, const CameraInput& input, float dt);
};

// ----------------------------------------------------------------- follow
//
// Third person: trails something else, rather than being driven directly. The
// mouse still swings you around it, so it is orbit with two additions — the
// target moves, and the camera is allowed to lag behind it.
//
// The lag is the whole point. A camera welded to a character transmits every
// twitch of their movement into the view and is exhausting to watch. Easing
// toward them instead absorbs the twitches and keeps the big movements.
//
// The easing is math/scalar.h's damp(), which is frame-rate independent —
// *almost*. For a target standing still it is exact. For one that keeps moving
// the lag settles at `speed * half_life / ln(2)`, approached from below as the
// frame rate rises: measured, that is 1.60 m at 30 fps and 1.71 m at 240 for a
// character walking at 8 m/s, so under 10% across any frame rate worth having.
// The naive `camera += (target - camera) * 0.1f` everyone writes first is 8x
// apart over the same range, which is what "frame-rate independent" is worth.

struct FollowController {
    Vec3 target{ 0.0f, 0.0f, 0.0f };            // set this each frame
    Vec3 target_offset{ 0.0f, 1.6f, 0.0f };     // aim at the head, not the feet

    LookAngles look;

    float distance      = 6.0f;
    float min_distance  = 1.5f;
    float max_distance  = 30.0f;
    float zoom_speed    = 2.2f;
    float zoom_per_step = 0.12f;

    // How lazy the camera is. Larger lags further; 0 welds it to the target.
    float half_life = 0.12f;

    // Where the camera is actually pointing, easing toward target +
    // target_offset. Public because snapping it is sometimes the right thing,
    // and there is nothing to protect.
    Vec3 aim{ 0.0f, 0.0f, 0.0f };

    // Jump straight to the target with no easing. Call it after placing the
    // target the first time, and after anything that teleports — otherwise the
    // camera sweeps across the world from wherever it used to be.
    void snap();

    void update(Camera& camera, const CameraInput& input, float dt);
};

// -------------------------------------------------------------- follow 2D
//
// A 2D game's camera. The one thing that makes it feel different from simply
// tracking the player is the **deadzone**: a box in the middle of the screen
// that the player moves around inside without the camera budging at all. Only
// when they push past its edge does the camera start to move, and then only by
// as much as they overshot.
//
// That is what stops a platformer being seasick. Track the player exactly and
// every jump throws the whole world up and down; a deadzone lets small
// movements happen against a still background, which is where the calm comes
// from.
//
// The two axes are handled separately, so leaving diagonally moves both and
// leaving sideways moves only x. Sizing them differently is deliberate and
// usual: a wide, short box lets a character jump without the camera following
// while still keeping up as they run.

struct Follow2DController {
    Vec2 target{ 0.0f, 0.0f };     // where the player is, set each frame
    Vec2 position{ 0.0f, 0.0f };   // the centre of the view, in world units

    // Half-width and half-height of the box the target moves freely inside.
    // Zero on an axis makes the camera track it exactly on that axis.
    Vec2 deadzone{ 3.0f, 2.0f };

    float half_life  = 0.12f;      // easing once the target is outside the box
    float z_distance = 10.0f;      // how far back the camera sits from the plane

    void snap();

    void update(Camera& camera, float dt);
};

// ----------------------------------------------------------- screen shake
//
// A knock that fades. Any controller can be given one: run the controller,
// then apply this, and the shake is a transient nudge on top of wherever the
// camera was going to be.
//
// Trauma goes up when something happens and falls steadily back to zero. The
// shake is trauma **squared**, which is the detail that makes it usable —
// scaling linearly makes every event feel the same size, while squaring makes a
// small knock subtle and a big one violent. Half the trauma is a quarter of the
// shake.
//
// The movement is noise sampled along time, not a fresh random number each
// frame. Random numbers look like a broken cable; noise wanders the way a
// jolted camera does. Each axis gets its own seed, or they would move together
// and the shake would be a line rather than a rattle.
//
// **`frequency` has to be chosen against the lowest frame rate you care about**,
// which is the part that is easy to get wrong by feel. Sampled faster than the
// frame rate can follow, the noise turns back into the per-frame randomness it
// was chosen to avoid. Measured at 60 fps: neighbouring samples at 7 Hz are
// 0.24 apart, at 18 Hz they are 0.53 apart, and pure randomness is 0.66 — so 18
// Hz at 60 fps is very nearly no better than random. Hence a default of 7.

struct ScreenShake {
    float trauma = 0.0f;   // 0 to 1

    float decay_per_second = 1.0f;    // full trauma is gone after one second
    float max_offset       = 0.35f;   // metres, at full trauma
    float max_roll         = 0.06f;   // radians, about 3.5 degrees
    float frequency        = 7.0f;    // Hz — see the note above before raising

    float time = 0.0f;   // its own clock, so the noise has somewhere to walk

    // Adds to whatever is already there and clamps at 1, so two explosions at
    // once do not shake twice as hard as the world can take.
    void add(float amount);

    void update(float dt);

    // Nudges the camera. Call after the controller has placed it, every frame.
    void apply(Camera& camera) const;
};

}  // namespace d1::gfx
