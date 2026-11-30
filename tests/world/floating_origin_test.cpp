// tests/world/floating_origin_test.cpp
//
// The numbers in these tests came from measuring float precision against
// distance BEFORE the code was written, not from reading the code afterwards.
// The headline: at a thousand kilometres from the origin a float's smallest
// step is 6.25 cm, so a centimetre of movement simply does not exist.
//
// One trap worth knowing, because it made the first version of the proof report
// zero error everywhere: **round numbers are exactly representable in a float.**
// Measuring precision with 1000.0 and 2000.0 proves nothing. Every value below
// that is meant to be awkward, is.

#include "d1/world/floating_origin.h"
#include "tests/test.h"

#include <cmath>

namespace {

// Deliberately not representable exactly in binary floating point.
constexpr double awkward = 0.31415926535;

}  // namespace

D1_TEST(a_float_cannot_hold_a_big_world) {
    // The measurement this whole file exists because of. Not a property of our
    // code -- a property of float -- but the design rests on it, so it is
    // pinned here rather than trusted to memory.
    const float near_origin = 100.0f;
    const float step_near   = std::nextafterf(near_origin, 2e30f) - near_origin;
    CHECK_LT(step_near, 0.0001f);          // 8 micrometres: fine

    const float far_out   = 1.0e6f;        // a thousand kilometres
    const float step_far  = std::nextafterf(far_out, 2e30f) - far_out;
    CHECK_GT(step_far, 0.06f);             // 6.25 cm: a centimetre is invisible

    // Which means exactly this: the move does not happen.
    CHECK(static_cast<float>(1.0e6 + 0.01) == far_out);

    // And in double, at the same distance, it happens fine.
    CHECK(1.0e6 + 0.01 != 1.0e6);
}

D1_TEST(rebasing_keeps_precision_no_matter_how_far_out_the_world_goes) {
    d1::FloatingOrigin space;

    // Six thousand kilometres from the origin -- the far side of a planet.
    const d1::DVec3 somewhere{ 6.371e6 + awkward, awkward, -awkward };
    space.set_origin(somewhere);

    // An object one CENTIMETRE away from that. A centimetre is the honest test
    // here: at this distance a float's step is about half a metre, so a whole
    // metre is exactly two steps and survives the naive route by luck. Detail
    // finer than the step does not.
    const d1::DVec3 neighbour = somewhere + d1::DVec3{ 0.01, 0.0, 0.0 };
    const d1::Vec3  local     = space.to_local(neighbour);

    CHECK_NEAR(local.x, 0.01f, 1e-5f);
    CHECK_NEAR(local.y, 0.0f, 1e-5f);

    // The naive version, for contrast: subtract AFTER narrowing to float. Both
    // values round to the same float, so the centimetre is not merely
    // inaccurate -- it is gone.
    const float naive = static_cast<float>(neighbour.x) - static_cast<float>(somewhere.x);
    CHECK_EQ(naive, 0.0f);

    // One metre, for the record, does survive at this distance: it is two whole
    // float steps. Written down because it is exactly the coincidence that made
    // the first version of this test assert the wrong thing.
    const float a_metre = static_cast<float>(somewhere.x + 1.0) - static_cast<float>(somewhere.x);
    CHECK_NEAR(a_metre, 1.0f, 1e-3f);
}

D1_TEST(a_round_trip_through_the_origin_comes_back) {
    d1::FloatingOrigin space;
    space.set_origin({ 1.0e7 + awkward, -awkward, awkward });

    const d1::DVec3 original{ 1.0e7 + awkward + 137.25, -awkward + 9.5, awkward - 44.0 };
    const d1::Vec3  local = space.to_local(original);
    const d1::DVec3 back  = space.to_world(local);

    // Sub-millimetre at ten thousand kilometres out, which is the entire claim.
    CHECK_LT(std::fabs(back.x - original.x), 0.001);
    CHECK_LT(std::fabs(back.y - original.y), 0.001);
    CHECK_LT(std::fabs(back.z - original.z), 0.001);
}

D1_TEST(the_origin_only_moves_when_it_has_to) {
    d1::FloatingOrigin space(1000.0);
    CHECK_EQ(space.rebase_count(), uint64_t(0));

    // Inside the threshold: nothing happens, however many times it is asked.
    CHECK(!space.follow({ 500.0, 0.0, 0.0 }));
    CHECK(!space.follow({ 0.0, 900.0, 0.0 }));
    CHECK(!space.follow({ 999.0, 0.0, 0.0 }));
    CHECK_EQ(space.rebase_count(), uint64_t(0));
    CHECK((space.origin() == d1::DVec3{ 0.0, 0.0, 0.0 }));   // extra parens: the braces have commas in

    // Past it: the origin moves, exactly once.
    CHECK(space.follow({ 1001.0, 0.0, 0.0 }));
    CHECK_EQ(space.rebase_count(), uint64_t(1));
    CHECK_NEAR(space.origin().x, 1001.0, 1e-9);

    // And now it is the new origin that distance is measured from.
    CHECK(!space.follow({ 1500.0, 0.0, 0.0 }));
    CHECK_EQ(space.rebase_count(), uint64_t(1));
}

D1_TEST(the_threshold_is_a_distance_not_a_box) {
    // Diagonal drift must count. Checking each axis separately would let
    // something get 1.7x further away than intended before rebasing.
    d1::FloatingOrigin space(1000.0);

    // 900 on each of three axes is 1558 away: over the threshold, though no
    // single axis is.
    CHECK(space.follow({ 900.0, 900.0, 900.0 }));
    CHECK_EQ(space.rebase_count(), uint64_t(1));
}

D1_TEST(drifting_two_kilometres_keeps_the_error_invisible) {
    // Why the default is 2 km. Measured: at that drift the worst error is about
    // 20 micrometres, which is four orders of magnitude below anything a player
    // could see.
    const d1::FloatingOrigin space;
    CHECK_NEAR(space.rebase_distance(), 2000.0, 1e-9);

    d1::FloatingOrigin at_origin(2000.0);
    at_origin.set_origin({ awkward, -awkward, awkward });

    double worst = 0.0;
    for (double drift : { 500.0, 1000.0, 1500.0, 2000.0 }) {
        const d1::DVec3 point{ drift + awkward * 3.0, drift - awkward, drift + awkward };
        const d1::DVec3 back = at_origin.to_world(at_origin.to_local(point));
        worst = d1::max(worst, std::fabs(back.x - point.x));
    }
    CHECK_LT(worst, 0.0005);      // half a millimetre, with room to spare
}

D1_TEST(apply_floating_origin_places_entities_relative_to_the_origin) {
    d1::Scene          scene;
    d1::FloatingOrigin space;
    space.set_origin({ 1.0e6, 0.0, 0.0 });

    const d1::EntityId ship = scene.spawn();
    scene.add(ship, d1::WorldPosition{ { 1.0e6 + 50.0, 10.0, -20.0 } });
    scene.add(ship, d1::LocalTransform{});

    d1::apply_floating_origin(scene, space);

    const d1::LocalTransform* local = scene.get<d1::LocalTransform>(ship);
    REQUIRE(local != nullptr);
    CHECK_NEAR(local->value.position.x, 50.0f, 1e-3f);
    CHECK_NEAR(local->value.position.y, 10.0f, 1e-3f);
    CHECK_NEAR(local->value.position.z, -20.0f, 1e-3f);
}

D1_TEST(entities_without_both_components_are_left_alone) {
    // A big-world game mixes astronomically-placed objects with ordinary
    // parented ones. Something with a LocalTransform but no WorldPosition is
    // somebody's child and must not be moved.
    d1::Scene          scene;
    d1::FloatingOrigin space;
    space.set_origin({ 1.0e6, 0.0, 0.0 });

    const d1::EntityId instrument = scene.spawn();
    scene.add(instrument, d1::LocalTransform{ { .position = { 0.5f, 1.0f, 0.25f } } });

    const d1::EntityId placeless = scene.spawn();
    scene.add(placeless, d1::WorldPosition{ { 1.0e6, 0.0, 0.0 } });   // no LocalTransform

    d1::apply_floating_origin(scene, space);

    const d1::LocalTransform* local = scene.get<d1::LocalTransform>(instrument);
    REQUIRE(local != nullptr);
    CHECK_NEAR(local->value.position.x, 0.5f, 1e-6f);   // untouched
    CHECK_NEAR(local->value.position.y, 1.0f, 1e-6f);
    CHECK(scene.get<d1::LocalTransform>(placeless) == nullptr);   // and none invented
}

D1_TEST(a_rebase_moves_everything_together_so_nothing_appears_to_move) {
    // The property that makes rebasing invisible: after the origin jumps, every
    // object's local position changes, but the distances BETWEEN them do not.
    d1::Scene          scene;
    d1::FloatingOrigin space(1000.0);

    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();
    scene.add(a, d1::WorldPosition{ { 1.0e6 + awkward, 0.0, 0.0 } });
    scene.add(b, d1::WorldPosition{ { 1.0e6 + awkward + 30.0, 40.0, 0.0 } });
    scene.add(a, d1::LocalTransform{});
    scene.add(b, d1::LocalTransform{});

    space.set_origin({ 1.0e6 + awkward, 0.0, 0.0 });
    d1::apply_floating_origin(scene, space);
    const d1::Vec3 before = scene.get<d1::LocalTransform>(b)->value.position -
                            scene.get<d1::LocalTransform>(a)->value.position;
    CHECK_NEAR(d1::length(before), 50.0f, 1e-3f);      // 30/40/50 triangle

    // Fly far enough to force a rebase, then recompute.
    REQUIRE(space.follow({ 1.0e6 + awkward + 5000.0, 0.0, 0.0 }));
    d1::apply_floating_origin(scene, space);
    const d1::Vec3 after = scene.get<d1::LocalTransform>(b)->value.position -
                           scene.get<d1::LocalTransform>(a)->value.position;

    CHECK_NEAR(d1::length(after), 50.0f, 1e-3f);
    CHECK_NEAR(after.x, before.x, 1e-3f);
    CHECK_NEAR(after.y, before.y, 1e-3f);
}
