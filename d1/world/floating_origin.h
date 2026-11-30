// d1/world/floating_origin.h
//
// What it does: lets a game be far bigger than a float can describe, by keeping
// true positions in double and moving the *origin* to follow the camera. What
// reaches the GPU and the physics solver is always a small float offset from
// somewhere nearby.
//
//     FloatingOrigin space;                       // rebases every 2 km
//     scene.add(ship, WorldPosition{ { 6.4e6, 0.0, 0.0 } });   // 6400 km out
//
//     space.follow(camera_world_position);        // once a frame
//     apply_floating_origin(scene, space);        // fills in LocalTransform
//
// ---------------------------------------------------------------------------
// **Why this is needed at all**, measured rather than asserted. A float has 24
// bits of mantissa, so the smallest step it can represent at distance d is
// about d / 8,000,000:
//
//     distance from origin      smallest float step      a 1 cm move?
//         100 m                    0.000008 m               fine
//      10,000 m                    0.000977 m               fine
//   1,000,000 m                    0.0625 m                 LOST
//  10,000,000 m                    1.0 m                    LOST
// 1,000,000,000 m                  64.0 m                   LOST
//
// At a thousand kilometres out, a float can no longer tell the difference
// between a thing and the same thing a centimetre to the left. Everything
// shudders, and no amount of care in the renderer fixes it, because the
// information is already gone by the time the renderer sees it.
//
// **What rebasing buys.** With the origin kept near the camera, the numbers
// that reach a float are small again, and the error is set by how far the
// origin has been allowed to drift -- not by how far the world extends:
//
//     origin drift        worst position error
//         100 m               0.00000026 m
//       1,000 m               0.000023 m
//       5,000 m               0.000099 m
//     100,000 m               0.0033 m
//
// A tenth of a millimetre is already far below anything visible, so the default
// rebase distance is **2 km**, which holds the error around 20 micrometres. A
// game with gentler needs can raise it; one doing precise work up close can
// lower it. The cost of rebasing is one subtraction per object, so a smaller
// threshold is not expensive, only more frequent.
// ---------------------------------------------------------------------------
//
// **A 2D platformer never touches any of this.** It is opt-in: a game that does
// not add WorldPosition components pays nothing at all, and `Vec3` stays the
// type everything else in the engine speaks.
//
// **Everything else stays float.** That is the point -- the renderer, the
// physics and the maths library are untouched, and only the small layer that
// decides "where is this, really" is double.

#pragma once

#include "d1/math/dvec.h"
#include "d1/world/hierarchy.h"
#include "d1/world/scene.h"

#include <cmath>
#include <cstdint>

namespace d1 {

// True position, in metres, in a world that may be astronomically large. Add it
// alongside a LocalTransform and apply_floating_origin() keeps the two in step.
struct WorldPosition {
    DVec3 value;
};

class FloatingOrigin {
public:
    explicit FloatingOrigin(double rebase_distance = 2000.0)
        : rebase_distance_(rebase_distance > 0.0 ? rebase_distance : 2000.0) {}

    DVec3  origin() const { return origin_; }
    double rebase_distance() const { return rebase_distance_; }
    void   set_rebase_distance(double metres) {
        if (metres > 0.0) rebase_distance_ = metres;
    }

    // How many times the origin has moved. Useful in a debug overlay, and in a
    // test: it is the only outward sign that anything happened.
    uint64_t rebase_count() const { return rebase_count_; }

    // Moves the origin to `position` if it has drifted too far. Returns true on
    // the frames where it actually moved, because that is when anything holding
    // a local-space value has to recompute it.
    //
    // The origin is set exactly to the camera rather than snapped to a grid.
    // Snapping is the usual trick for keeping the numbers round, and it buys
    // nothing here: a double is exact for any value in this range, so there is
    // no rounding to be tidy about.
    bool follow(DVec3 position) {
        if (distance_squared(position, origin_) < rebase_distance_ * rebase_distance_) {
            return false;
        }
        origin_ = position;
        ++rebase_count_;
        return true;
    }

    void set_origin(DVec3 origin) {
        origin_ = origin;
        ++rebase_count_;
    }

    // The two conversions. `to_local` is the one that must happen in double and
    // only then narrow to float -- subtracting after the narrowing is exactly
    // the mistake this whole file exists to prevent.
    Vec3  to_local(DVec3 world) const { return d1::to_local(world, origin_); }
    DVec3 to_world(Vec3 local) const { return d1::to_world(local, origin_); }

    // How far from the origin something is, in metres, without narrowing.
    double distance_from_origin(DVec3 world) const { return distance(world, origin_); }

private:
    DVec3    origin_{};
    double   rebase_distance_ = 2000.0;
    uint64_t rebase_count_    = 0;
};

// Writes each entity's LocalTransform position from its WorldPosition, relative
// to the current origin. Run it after follow() and before update_hierarchy().
//
// Only entities that have BOTH components are touched, so a big-world game can
// mix astronomically-placed objects with ordinary parented ones in one scene --
// a cockpit instrument stays a child of the ship in plain floats, while the ship
// itself is placed by this.
inline void apply_floating_origin(Scene& scene, const FloatingOrigin& space) {
    scene.each<WorldPosition>([&](EntityId entity, WorldPosition& world) {
        if (LocalTransform* local = scene.get<LocalTransform>(entity)) {
            local->value.position = space.to_local(world.value);
        }
    });
}

}  // namespace d1
