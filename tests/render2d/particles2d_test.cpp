// tests/render2d/particles2d_test.cpp
//
// An emitter has a clock, a random draw and an integration in it, and all three
// have right answers that a picture cannot check. So:
//
//   - the emission clock is checked against **counting** — how many particles
//     ten seconds of a given rate should produce — rather than against a
//     remembered per-frame number;
//   - the motion is checked against the **analytic solution** of
//     `dv/dt = g - k*v`, which is a second, independent route to the answer and
//     the one the scratchpad proof used before any of this was written;
//   - the shapes are checked against their **geometry** — an equal-area ring of
//     a disc must hold an equal share of the points, which is what catches the
//     `u * radius` sampling that looks fine and is not.
//
// Whether any of it looks like fire is judged by looking at
// examples/16_particles, the same split as every other renderer here.
//
// Several tests look at `emitter.particles()` rather than counting them. That
// is step 15b's lesson applied before it could bite again: a test that counts
// what a system produced cannot tell a right answer from a wrong one in the
// right quantity.

#include "d1/core/random.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/texture.h"
#include "d1/math/scalar.h"
#include "d1/math/track.h"
#include "d1/math/vec.h"
#include "d1/render2d/particles2d.h"
#include "d1/render2d/sprite_batch.h"
#include "tests/test.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using d1::Random;
using d1::Vec2;
using d1::Vec4;
using d1::render2d::advance_particle;
using d1::render2d::EmitBatch;
using d1::render2d::emit_count;
using d1::render2d::emit_fraction;
using d1::render2d::EmitShape;
using d1::render2d::EmitterSettings;
using d1::render2d::max_emitter_capacity;
using d1::render2d::MotionStep;
using d1::render2d::motion_step;
using d1::render2d::Particle;
using d1::render2d::ParticleEmitter;
using d1::render2d::particle_sprite;
using d1::render2d::spawn_particle;
using d1::render2d::Sprite;
using d1::render2d::SpriteBatch;

namespace {

// Settings that hold still: nothing dies, nothing moves on its own, and the
// only thing left to observe is what the emitter did with them.
EmitterSettings inert_settings() {
    EmitterSettings settings;
    settings.rate     = 60.0f;
    settings.lifetime = { 1000.0f, 1000.0f };
    settings.speed    = { 0.0f, 0.0f };
    settings.spread   = 0.0f;
    settings.size     = { 1.0f, 1.0f };
    settings.gravity  = { 0.0f, 0.0f };
    settings.drag     = 0.0f;
    return settings;
}

}  // namespace

// ---------------------------------------------------------------------------
// The emission clock

D1_TEST(a_rate_below_the_frame_rate_still_emits) {
    // The whole reason the accumulator exists: int(rate * dt) is zero for every
    // rate under 60 at 60 fps, forever.
    const float dt = 1.0f / 60.0f;

    for (float rate : { 0.5f, 5.0f, 10.0f, 45.0f, 59.0f }) {
        float accumulator = 0.0f;
        int   total       = 0;
        for (int frame = 0; frame < 600; ++frame)
            total += emit_count(accumulator, rate, dt, 1000000).emitted;

        const int expected = static_cast<int>(rate * 10.0f);
        CHECK_GE(total, expected - 1);
        CHECK_LE(total, expected);
    }
}

D1_TEST(the_emission_count_survives_a_jittery_frame_time) {
    Random rng(12345);
    float  accumulator = 0.0f, elapsed = 0.0f;
    int    total = 0;

    while (elapsed < 10.0f) {
        const float dt = 1.0f / rng.range(55.0f, 65.0f);
        elapsed += dt;
        total += emit_count(accumulator, 45.0f, dt, 1000000).emitted;
    }

    CHECK_NEAR(total, 45.0 * elapsed, 1.5);
}

D1_TEST(particles_that_do_not_fit_are_dropped_rather_than_carried) {
    float accumulator = 0.0f;

    // A 250 ms hitch at 2000 a second is 500 at one instant, and only 20 fit.
    const EmitBatch batch = emit_count(accumulator, 2000.0f, 0.25f, 20);
    CHECK_EQ(batch.emitted, 20);
    CHECK_EQ(batch.dropped, 480);

    // The accumulator kept the fraction and none of the backlog, so the next
    // frame is an ordinary frame rather than a second lump.
    CHECK_LT(accumulator, 1.0f);
    CHECK_GE(accumulator, 0.0f);

    const EmitBatch next = emit_count(accumulator, 2000.0f, 1.0f / 60.0f, 1000);
    CHECK_LE(next.emitted, 34);
    CHECK_EQ(next.dropped, 0);
}

D1_TEST(the_emission_clock_refuses_nonsense_without_poisoning_itself) {
    float accumulator = 0.25f;

    CHECK_EQ(emit_count(accumulator, 0.0f, 0.016f, 100).emitted, 0);
    CHECK_EQ(accumulator, 0.25f);          // untouched, not reset

    CHECK_EQ(emit_count(accumulator, -5.0f, 0.016f, 100).emitted, 0);
    CHECK_EQ(accumulator, 0.25f);

    CHECK_EQ(emit_count(accumulator, 100.0f, 0.0f, 100).emitted, 0);
    CHECK_EQ(accumulator, 0.25f);

    CHECK_EQ(emit_count(accumulator, 100.0f, -1.0f, 100).emitted, 0);
    CHECK_EQ(accumulator, 0.25f);

    // No room is not an error, it is a full emitter.
    const EmitBatch none = emit_count(accumulator, 600.0f, 0.1f, 0);
    CHECK_EQ(none.emitted, 0);
    CHECK_GT(none.dropped, 0);
}

D1_TEST(an_absurd_rate_does_not_overflow_the_cast_to_int) {
    // The guard that matters is on the *conversion*, not the arithmetic: this
    // is far past what an int holds, and converting it would be undefined
    // behaviour rather than a large number. Under the debug preset,
    // float-cast-overflow aborts the run if this is got wrong.
    float accumulator = 0.0f;

    const EmitBatch huge = emit_count(accumulator, 1e18f, 1.0f, 64);
    CHECK_EQ(huge.emitted, 64);
    CHECK_GE(huge.dropped, 0);
    CHECK(std::isfinite(accumulator));
    CHECK_LT(accumulator, 1.0f);

    // And a whole day of frame time at a sane rate.
    accumulator = 0.0f;
    const EmitBatch long_frame = emit_count(accumulator, 5000.0f, 86400.0f, 128);
    CHECK_EQ(long_frame.emitted, 128);
    CHECK(std::isfinite(accumulator));
}

D1_TEST(emission_fractions_are_spread_across_the_frame_in_order) {
    const float dt = 1.0f / 60.0f;

    // Four due in one frame: they should land at four increasing instants
    // inside it, not all at the end.
    float           accumulator = 0.0f;
    const float     before      = accumulator;
    const EmitBatch batch       = emit_count(accumulator, 240.0f, dt, 100);
    REQUIRE_EQ(batch.emitted, 4);

    float last = -1.0f;
    for (int i = 0; i < batch.emitted; ++i) {
        const float f = emit_fraction(before, 240.0f, dt, i);
        CHECK_GT(f, last);
        CHECK_GE(f, 0.0f);
        CHECK_LE(f, 1.0f);
        last = f;
    }

    // Evenly, since the rate is constant: 0.25, 0.5, 0.75, 1.0.
    CHECK_NEAR(emit_fraction(before, 240.0f, dt, 0), 0.25, 1e-5);
    CHECK_NEAR(emit_fraction(before, 240.0f, dt, 3), 1.0, 1e-5);
}

D1_TEST(a_carried_fraction_shifts_where_the_next_ones_land) {
    const float dt = 1.0f / 60.0f;

    // Half a particle already banked means the first of the next frame comes
    // due half as far in as it otherwise would.
    const float fresh  = emit_fraction(0.0f, 120.0f, dt, 0);
    const float banked = emit_fraction(0.5f, 120.0f, dt, 0);
    CHECK_LT(banked, fresh);
    CHECK_NEAR(fresh, 0.5, 1e-5);
    CHECK_NEAR(banked, 0.25, 1e-5);
}

// ---------------------------------------------------------------------------
// Motion, against the closed form

D1_TEST(motion_under_drag_matches_the_analytic_answer_at_any_frame_rate) {
    const Vec2  gravity{ 0.0f, -980.0f };
    const float drag  = 2.0f;
    const float v0    = 400.0f;
    const float total = 2.0f;

    // dv/dt = g - k*v solved, which is a different route from the one the code
    // takes: this is the answer, not a finer-grained version of the method.
    const double terminal = double(gravity.y) / double(drag);
    const double exact_v  = terminal + (double(v0) - terminal) * std::exp(-double(drag) * double(total));
    const double exact_x  = terminal * double(total) +
                           (double(v0) - terminal) * (1.0 - std::exp(-double(drag) * double(total))) / double(drag);

    for (int fps : { 30, 60, 144, 240 }) {
        const float dt    = 1.0f / static_cast<float>(fps);
        const int   steps = static_cast<int>(total * static_cast<float>(fps) + 0.5f);

        Particle particle;
        particle.velocity = { 0.0f, v0 };
        particle.lifetime = 1e9f;

        const MotionStep step = motion_step(gravity, drag, dt);
        for (int s = 0; s < steps; ++s) advance_particle(particle, step);

        // Exact, not merely close: every frame rate lands on the same answer,
        // which is the property `v *= (1 - k*dt)` does not have.
        CHECK_NEAR(particle.velocity.y, exact_v, 0.05);
        CHECK_NEAR(particle.position.y, exact_x, 0.05);
    }
}

D1_TEST(motion_without_drag_is_a_parabola_exactly) {
    const Vec2  gravity{ 0.0f, -980.0f };
    const float v0 = 400.0f;
    const float dt = 1.0f / 60.0f;

    Particle particle;
    particle.velocity = { 0.0f, v0 };
    particle.lifetime = 1e9f;

    const MotionStep step = motion_step(gravity, 0.0f, dt);
    for (int s = 0; s < 120; ++s) advance_particle(particle, step);

    const double t = 2.0;
    CHECK_NEAR(particle.position.y, double(v0) * t + 0.5 * double(gravity.y) * t * t, 0.05);
    CHECK_NEAR(particle.velocity.y, double(v0) + double(gravity.y) * t, 0.01);
}

D1_TEST(drag_never_reverses_a_velocity_however_large_it_is) {
    // The failure mode of the familiar form: (1 - drag*dt) goes negative as
    // soon as drag*dt > 1, and the particle flies backwards. An exponential
    // cannot, because exp() of a negative number is positive.
    for (float drag : { 5.0f, 30.0f, 60.0f, 120.0f, 10000.0f }) {
        for (int fps : { 15, 30, 60 }) {
            const float dt = 1.0f / static_cast<float>(fps);

            Particle particle;
            particle.velocity = { 100.0f, 0.0f };
            particle.lifetime = 1e9f;

            const MotionStep step = motion_step({ 0.0f, 0.0f }, drag, dt);
            // Not `> 0`: at drag 10000 and 15 fps this is exp(-666), which
            // underflows a float to exactly zero. That is the right answer
            // rather than a broken one — a decay of zero means every bit of
            // velocity is gone inside one frame, and the particle lands on
            // terminal velocity instead of past it. What must never happen is
            // a *negative* multiplier, which is precisely what `1 - drag*dt`
            // produces here and why this is an exponential.
            CHECK_GE(step.decay, 0.0f);
            CHECK_LE(step.decay, 1.0f);

            advance_particle(particle, step);
            CHECK_GE(particle.velocity.x, 0.0f);       // slowed, never flipped
            CHECK_LE(particle.velocity.x, 100.0f);
            CHECK_GE(particle.position.x, 0.0f);       // and it went forwards
        }
    }
}

D1_TEST(a_particle_settles_at_terminal_velocity_rather_than_accelerating_forever) {
    const Vec2  gravity{ 0.0f, 500.0f };
    const float drag = 4.0f;

    Particle particle;
    particle.lifetime = 1e9f;

    const MotionStep step = motion_step(gravity, drag, 1.0f / 60.0f);
    CHECK_NEAR(step.terminal.y, 125.0, 1e-4);   // 500 / 4

    for (int s = 0; s < 600; ++s) advance_particle(particle, step);
    CHECK_NEAR(particle.velocity.y, 125.0, 0.01);
}

D1_TEST(a_step_advances_age_and_rotation) {
    Particle particle;
    particle.lifetime = 10.0f;
    particle.spin     = 2.0f;

    const MotionStep step = motion_step({ 0.0f, 0.0f }, 0.0f, 0.5f);
    advance_particle(particle, step);

    CHECK_NEAR(particle.age, 0.5, 1e-6);
    CHECK_NEAR(particle.rotation, 1.0, 1e-6);
}

// ---------------------------------------------------------------------------
// Birth, and the shapes

D1_TEST(a_disc_emitter_fills_its_area_evenly_rather_than_its_radius) {
    // The check that catches `radius * u`: equal-area rings must hold equal
    // counts. The naive sampling puts 2.24x too many in the middle ring.
    EmitterSettings settings;
    settings.shape      = EmitShape::Circle;
    settings.shape_size = { 100.0f, 0.0f };
    settings.speed      = { 0.0f, 0.0f };

    Random           rng(9001);
    const int        rings = 5;
    const int        n     = 200000;
    std::vector<int> bands(static_cast<size_t>(rings), 0);

    for (int i = 0; i < n; ++i) {
        const Particle p  = spawn_particle(settings, rng);
        const float    r2 = p.position.x * p.position.x + p.position.y * p.position.y;
        CHECK_LE(r2, 100.0f * 100.0f + 1.0f);   // inside the disc, always
        const int band = std::min(static_cast<int>(r2 / (100.0f * 100.0f) * static_cast<float>(rings)),
                                  rings - 1);
        ++bands[static_cast<size_t>(band)];
    }

    for (int i = 0; i < rings; ++i) {
        const double share = double(bands[static_cast<size_t>(i)]) / double(n / rings);
        CHECK_GT(share, 0.97);
        CHECK_LT(share, 1.03);
    }
}

D1_TEST(a_ring_emitter_puts_everything_on_the_rim) {
    EmitterSettings settings;
    settings.shape      = EmitShape::Ring;
    settings.shape_size = { 40.0f, 0.0f };
    settings.speed      = { 0.0f, 0.0f };

    Random rng(5);
    for (int i = 0; i < 2000; ++i) {
        const Particle p = spawn_particle(settings, rng);
        CHECK_NEAR(std::sqrt(p.position.x * p.position.x + p.position.y * p.position.y), 40.0, 1e-3);
    }
}

D1_TEST(a_rect_emitter_stays_inside_its_half_extents) {
    EmitterSettings settings;
    settings.shape      = EmitShape::Rect;
    settings.shape_size = { 30.0f, 10.0f };
    settings.speed      = { 0.0f, 0.0f };

    Random rng(6);
    float  widest = 0.0f, tallest = 0.0f;
    for (int i = 0; i < 5000; ++i) {
        const Particle p = spawn_particle(settings, rng);
        CHECK_LE(std::fabs(p.position.x), 30.0f);
        CHECK_LE(std::fabs(p.position.y), 10.0f);
        widest  = d1::max(widest, std::fabs(p.position.x));
        tallest = d1::max(tallest, std::fabs(p.position.y));
    }
    // And actually uses the whole rectangle, rather than hugging the middle.
    CHECK_GT(widest, 29.0f);
    CHECK_GT(tallest, 9.5f);
}

D1_TEST(a_line_emitter_lies_along_its_angle) {
    EmitterSettings settings;
    settings.shape       = EmitShape::Line;
    settings.shape_size  = { 50.0f, 0.0f };
    settings.shape_angle = d1::half_pi;   // turned to vertical
    settings.speed       = { 0.0f, 0.0f };

    Random rng(7);
    for (int i = 0; i < 1000; ++i) {
        const Particle p = spawn_particle(settings, rng);
        CHECK_NEAR(p.position.x, 0.0, 1e-4);
        CHECK_LE(std::fabs(p.position.y), 50.0f + 1e-3f);
    }
}

D1_TEST(a_point_emitter_starts_everything_at_the_same_place) {
    EmitterSettings settings;
    settings.shape = EmitShape::Point;
    settings.speed = { 10.0f, 10.0f };

    Random rng(8);
    for (int i = 0; i < 100; ++i) {
        const Particle p = spawn_particle(settings, rng);
        CHECK_EQ(p.position.x, 0.0f);
        CHECK_EQ(p.position.y, 0.0f);
    }
}

D1_TEST(radial_velocity_aims_away_from_the_middle) {
    EmitterSettings settings;
    settings.shape           = EmitShape::Ring;
    settings.shape_size      = { 20.0f, 0.0f };
    settings.speed           = { 100.0f, 100.0f };
    settings.spread          = 0.0f;
    settings.radial_velocity = true;

    Random rng(9);
    for (int i = 0; i < 500; ++i) {
        const Particle p = spawn_particle(settings, rng);
        // Velocity parallel to the offset means the cross product is zero and
        // the dot product is positive: pointing out, not in.
        const float cross = p.position.x * p.velocity.y - p.position.y * p.velocity.x;
        const float dot   = p.position.x * p.velocity.x + p.position.y * p.velocity.y;
        CHECK_NEAR(cross, 0.0, 0.2);
        CHECK_GT(dot, 0.0f);
    }
}

D1_TEST(radial_velocity_on_a_point_emitter_falls_back_to_the_named_direction) {
    // There is no outward at the centre, and atan2(0, 0) is not an answer.
    EmitterSettings settings;
    settings.shape           = EmitShape::Point;
    settings.speed           = { 50.0f, 50.0f };
    settings.spread          = 0.0f;
    settings.direction       = d1::half_pi;
    settings.radial_velocity = true;

    Random rng(10);
    for (int i = 0; i < 50; ++i) {
        const Particle p = spawn_particle(settings, rng);
        CHECK_NEAR(p.velocity.x, 0.0, 1e-3);
        CHECK_NEAR(p.velocity.y, 50.0, 1e-3);
    }
}

D1_TEST(spread_and_direction_bound_the_arc_a_particle_leaves_on) {
    EmitterSettings settings;
    settings.speed     = { 100.0f, 100.0f };
    settings.direction = 0.0f;
    settings.spread    = 0.5f;

    Random rng(11);
    float  lowest = 1e9f, highest = -1e9f;
    for (int i = 0; i < 20000; ++i) {
        const Particle p     = spawn_particle(settings, rng);
        const float    angle = std::atan2(p.velocity.y, p.velocity.x);
        CHECK_GE(angle, -0.2501f);
        CHECK_LE(angle, 0.2501f);
        lowest  = d1::min(lowest, angle);
        highest = d1::max(highest, angle);
    }
    CHECK_LT(lowest, -0.24f);    // and the whole arc gets used
    CHECK_GT(highest, 0.24f);
}

D1_TEST(a_range_with_equal_ends_is_a_constant) {
    EmitterSettings settings;
    settings.lifetime = { 2.0f, 2.0f };
    settings.size     = { 5.0f, 5.0f };
    settings.speed    = { 0.0f, 0.0f };

    Random rng(12);
    for (int i = 0; i < 100; ++i) {
        const Particle p = spawn_particle(settings, rng);
        CHECK_EQ(p.lifetime, 2.0f);
        CHECK_EQ(p.size, 5.0f);
    }
}

D1_TEST(a_negative_lifetime_is_clamped_rather_than_stored) {
    EmitterSettings settings;
    settings.lifetime = { -5.0f, -5.0f };

    Random rng(13);
    for (int i = 0; i < 20; ++i) CHECK_EQ(spawn_particle(settings, rng).lifetime, 0.0f);
}

// ---------------------------------------------------------------------------
// What a particle becomes

D1_TEST(a_life_fraction_is_bounded_and_survives_a_zero_lifetime) {
    Particle particle;
    particle.lifetime = 2.0f;

    particle.age = 0.0f;
    CHECK_EQ(particle.life_fraction(), 0.0f);
    particle.age = 1.0f;
    CHECK_NEAR(particle.life_fraction(), 0.5, 1e-6);
    particle.age = 2.0f;
    CHECK_EQ(particle.life_fraction(), 1.0f);
    particle.age = 100.0f;
    CHECK_EQ(particle.life_fraction(), 1.0f);   // saturated, not extrapolated

    particle.lifetime = 0.0f;
    CHECK_EQ(particle.life_fraction(), 1.0f);   // and not a division by zero
    CHECK(std::isfinite(particle.life_fraction()));
}

D1_TEST(an_empty_track_leaves_its_property_alone) {
    // The trap this avoids: an empty Track<Vec4> answers transparent black, so
    // treating "no track" as "read the track" would make every particle in
    // settings that only wanted a size curve invisible.
    EmitterSettings settings;   // both tracks empty
    Particle        particle;
    particle.size = 12.0f;
    particle.tint = { 0.5f, 0.6f, 0.7f, 0.8f };

    const Sprite sprite = particle_sprite(particle, settings);
    CHECK_EQ(sprite.size.x, 12.0f);
    CHECK_EQ(sprite.size.y, 12.0f);
    CHECK_EQ(sprite.colour.x, 0.5f);
    CHECK_EQ(sprite.colour.w, 0.8f);
}

D1_TEST(the_tracks_scale_the_draw_a_particle_was_born_with) {
    EmitterSettings settings;
    settings.size_over_life   = d1::from_to_track(1.0f, 0.5f);
    const Vec4 opaque_white{ 1, 1, 1, 1 };
    const Vec4 clear_white{ 1, 1, 1, 0 };
    settings.colour_over_life = d1::from_to_track(opaque_white, clear_white);

    Particle particle;
    particle.size     = 20.0f;
    particle.lifetime = 1.0f;
    particle.tint     = { 1.0f, 0.5f, 0.25f, 1.0f };

    particle.age            = 0.0f;
    const Sprite at_birth   = particle_sprite(particle, settings);
    particle.age            = 0.5f;
    const Sprite at_middle  = particle_sprite(particle, settings);
    particle.age            = 1.0f;
    const Sprite at_the_end = particle_sprite(particle, settings);

    CHECK_NEAR(at_birth.size.y, 20.0, 1e-4);
    CHECK_NEAR(at_middle.size.y, 15.0, 1e-4);
    CHECK_NEAR(at_the_end.size.y, 10.0, 1e-4);

    // The tint multiplies rather than replaces, so the particle's own colour
    // survives while the track's alpha falls.
    CHECK_NEAR(at_middle.colour.y, 0.5, 1e-4);
    CHECK_NEAR(at_middle.colour.w, 0.5, 1e-4);
    CHECK_NEAR(at_the_end.colour.w, 0.0, 1e-4);
}

D1_TEST(aspect_makes_a_streak_out_of_a_square) {
    EmitterSettings settings;
    settings.aspect = 0.25f;

    Particle particle;
    particle.size = 40.0f;

    const Sprite sprite = particle_sprite(particle, settings);
    CHECK_NEAR(sprite.size.x, 10.0, 1e-4);
    CHECK_NEAR(sprite.size.y, 40.0, 1e-4);
}

D1_TEST(a_sprite_carries_the_emitters_texture_layer_and_uv) {
    d1::gfx::Texture2D texture;

    EmitterSettings settings;
    settings.texture = &texture;
    settings.layer   = 7;
    settings.uv_rect = { 0.25f, 0.25f, 0.5f, 0.5f };

    Particle particle;
    particle.position = { 12.0f, 34.0f };
    particle.rotation = 1.5f;

    const Sprite sprite = particle_sprite(particle, settings);
    CHECK(sprite.texture == &texture);
    CHECK_EQ(sprite.layer, 7);
    CHECK_EQ(sprite.uv_rect.x, 0.25f);
    CHECK_EQ(sprite.centre.x, 12.0f);
    CHECK_EQ(sprite.centre.y, 34.0f);
    CHECK_EQ(sprite.rotation, 1.5f);
}

// ---------------------------------------------------------------------------
// The emitter as a whole

D1_TEST(an_emitter_reaches_the_population_its_rate_and_lifetime_imply) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 100.0f;
    settings.lifetime        = { 2.0f, 2.0f };

    ParticleEmitter emitter;
    emitter.create(settings, 1000, 42);

    for (int frame = 0; frame < 600; ++frame) emitter.update(1.0f / 60.0f);

    // rate * lifetime, within one frame's worth of emission.
    CHECK_GE(emitter.alive(), size_t(198));
    CHECK_LE(emitter.alive(), size_t(202));
    CHECK_EQ(emitter.dropped(), size_t(0));
}

D1_TEST(an_emitter_never_exceeds_its_capacity_and_counts_what_it_refused) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 1000.0f;
    settings.lifetime        = { 10.0f, 10.0f };

    ParticleEmitter emitter;
    emitter.create(settings, 64, 42);

    for (int frame = 0; frame < 120; ++frame) {
        emitter.update(1.0f / 60.0f);
        CHECK_LE(emitter.alive(), emitter.capacity());
    }

    CHECK_EQ(emitter.alive(), size_t(64));
    CHECK_GT(emitter.dropped(), size_t(0));

    emitter.reset_counters();
    CHECK_EQ(emitter.dropped(), size_t(0));
}

D1_TEST(a_moving_emitter_lays_an_even_stream_rather_than_beads) {
    // The measurement that decided sub-frame birth placement, as a test. With
    // the emitter moving 300 units a second and emitting 120 a second, every
    // gap should be 2.5 units; placing them all at the end of the frame gives
    // alternating gaps of 0 and 5.
    EmitterSettings settings = inert_settings();
    settings.rate            = 120.0f;

    ParticleEmitter emitter;
    emitter.create(settings, 10000, 1234);
    emitter.warp_to({ 0.0f, 0.0f });

    const float dt    = 1.0f / 60.0f;
    const float speed = 300.0f;
    for (int frame = 0; frame < 120; ++frame) {
        emitter.set_position({ static_cast<float>(frame + 1) * speed * dt, 0.0f });
        emitter.update(dt);
    }

    // Sorted, because swap-removal means the vector is not in birth order —
    // which is itself part of the design, and is why this looks at positions
    // rather than at the order they came in.
    std::vector<float> xs;
    for (const Particle& p : emitter.particles()) xs.push_back(p.position.x);
    REQUIRE(xs.size() >= size_t(200));
    std::sort(xs.begin(), xs.end());

    for (size_t i = 1; i < xs.size(); ++i) CHECK_NEAR(xs[i] - xs[i - 1], 2.5, 1e-3);
}

D1_TEST(warping_an_emitter_does_not_draw_a_line_from_where_it_was) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 600.0f;

    ParticleEmitter emitter;
    emitter.create(settings, 1000, 1);
    emitter.warp_to({ 0.0f, 0.0f });
    emitter.update(1.0f / 60.0f);

    // Teleport, then emit: nothing should be left along the way.
    emitter.clear();
    emitter.warp_to({ 1000.0f, 0.0f });
    emitter.update(1.0f / 60.0f);

    REQUIRE(emitter.particles().size() > size_t(0));
    for (const Particle& p : emitter.particles()) CHECK_NEAR(p.position.x, 1000.0, 1e-3);
}

D1_TEST(a_burst_puts_everything_at_the_emitter_now) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 0.0f;

    ParticleEmitter emitter;
    emitter.create(settings, 500, 2);
    emitter.warp_to({ 50.0f, 60.0f });
    emitter.set_emitting(false);

    emitter.burst(100);
    CHECK_EQ(emitter.alive(), size_t(100));
    for (const Particle& p : emitter.particles()) {
        CHECK_EQ(p.position.x, 50.0f);
        CHECK_EQ(p.position.y, 60.0f);
        CHECK_EQ(p.age, 0.0f);
    }

    // A burst is not affected by `emitting`, and a rate of zero adds nothing.
    emitter.update(1.0f / 60.0f);
    CHECK_EQ(emitter.alive(), size_t(100));
}

D1_TEST(a_burst_larger_than_the_capacity_fills_it_and_counts_the_rest) {
    ParticleEmitter emitter;
    emitter.create(inert_settings(), 32, 3);

    emitter.burst(1000);
    CHECK_EQ(emitter.alive(), size_t(32));
    CHECK_EQ(emitter.dropped(), size_t(968));
}

D1_TEST(particles_die_when_their_lifetime_is_up) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 0.0f;
    settings.lifetime        = { 0.5f, 0.5f };

    ParticleEmitter emitter;
    emitter.create(settings, 100, 4);
    emitter.burst(50);
    CHECK_EQ(emitter.alive(), size_t(50));

    for (int frame = 0; frame < 29; ++frame) emitter.update(1.0f / 60.0f);
    CHECK_EQ(emitter.alive(), size_t(50));   // 0.483 s, still going

    for (int frame = 0; frame < 2; ++frame) emitter.update(1.0f / 60.0f);
    CHECK_EQ(emitter.alive(), size_t(0));    // past 0.5 s, all gone
}

D1_TEST(a_particle_born_already_over_is_never_kept) {
    EmitterSettings settings = inert_settings();
    settings.lifetime        = { 0.0f, 0.0f };
    settings.rate            = 600.0f;

    ParticleEmitter emitter;
    emitter.create(settings, 1000, 5);

    emitter.burst(100);
    CHECK_EQ(emitter.alive(), size_t(0));

    emitter.update(1.0f / 60.0f);
    CHECK_EQ(emitter.alive(), size_t(0));
}

D1_TEST(switching_emission_off_stops_new_particles_without_killing_the_old) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 120.0f;

    ParticleEmitter emitter;
    emitter.create(settings, 1000, 6);
    for (int frame = 0; frame < 30; ++frame) emitter.update(1.0f / 60.0f);

    const size_t before = emitter.alive();
    REQUIRE(before > size_t(0));

    emitter.set_emitting(false);
    for (int frame = 0; frame < 30; ++frame) emitter.update(1.0f / 60.0f);

    CHECK(!emitter.emitting());
    CHECK_EQ(emitter.alive(), before);   // nothing added, nothing removed
}

D1_TEST(clearing_an_emitter_empties_it_and_forgets_the_fraction) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 30.0f;   // half a particle a frame at 60 fps

    ParticleEmitter emitter;
    emitter.create(settings, 100, 7);
    emitter.update(1.0f / 60.0f);       // banks half a particle

    emitter.clear();
    CHECK_EQ(emitter.alive(), size_t(0));

    // With the fraction forgotten, the first frame after a clear emits nothing
    // — the same as the first frame after create().
    emitter.update(1.0f / 60.0f);
    CHECK_EQ(emitter.alive(), size_t(0));
    emitter.update(1.0f / 60.0f);
    CHECK_EQ(emitter.alive(), size_t(1));
}

D1_TEST(a_zero_or_negative_frame_does_not_move_or_emit_anything) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 600.0f;
    settings.speed           = { 100.0f, 100.0f };

    ParticleEmitter emitter;
    emitter.create(settings, 500, 8);
    emitter.update(1.0f / 60.0f);

    const size_t alive = emitter.alive();
    std::vector<Vec2> before;
    for (const Particle& p : emitter.particles()) before.push_back(p.position);

    emitter.update(0.0f);
    emitter.update(-1.0f);

    CHECK_EQ(emitter.alive(), alive);
    REQUIRE_EQ(emitter.particles().size(), before.size());
    for (size_t i = 0; i < before.size(); ++i) {
        CHECK_EQ(emitter.particles()[i].position.x, before[i].x);
        CHECK_EQ(emitter.particles()[i].position.y, before[i].y);
    }
}

D1_TEST(an_emitter_that_was_never_created_does_nothing_rather_than_crashing) {
    ParticleEmitter emitter;
    CHECK(!emitter.ok());
    CHECK_EQ(emitter.capacity(), size_t(0));

    emitter.update(1.0f / 60.0f);
    emitter.burst(10);
    CHECK_EQ(emitter.alive(), size_t(0));

    SpriteBatch batch;
    emitter.draw(batch);
    CHECK_EQ(batch.queued(), size_t(0));
}

D1_TEST(capacity_is_clamped_to_something_an_int_can_carry) {
    ParticleEmitter emitter;
    emitter.create(inert_settings(), max_emitter_capacity * 4, 9);
    CHECK_EQ(emitter.capacity(), size_t(max_emitter_capacity));

    ParticleEmitter tiny;
    tiny.create(inert_settings(), -5, 9);
    CHECK_EQ(tiny.capacity(), size_t(1));
}

D1_TEST(the_same_seed_gives_the_same_effect_twice) {
    EmitterSettings settings;
    settings.rate     = 200.0f;
    settings.lifetime = { 0.5f, 1.5f };
    settings.speed    = { 50.0f, 200.0f };
    settings.size     = { 4.0f, 12.0f };
    settings.gravity  = { 0.0f, 300.0f };
    settings.drag     = 1.2f;

    auto run = [&settings](std::uint64_t seed) {
        ParticleEmitter emitter;
        emitter.create(settings, 500, seed);
        for (int frame = 0; frame < 120; ++frame) emitter.update(1.0f / 60.0f);
        std::vector<float> out;
        for (const Particle& p : emitter.particles()) {
            out.push_back(p.position.x);
            out.push_back(p.position.y);
            out.push_back(p.size);
        }
        return out;
    };

    const std::vector<float> first  = run(4242);
    const std::vector<float> second = run(4242);
    const std::vector<float> other  = run(4243);

    CHECK(first == second);
    CHECK(first != other);
}

D1_TEST(drawing_queues_one_sprite_for_every_living_particle) {
    d1::gfx::Texture2D texture;

    EmitterSettings settings = inert_settings();
    settings.rate            = 120.0f;
    settings.texture         = &texture;
    settings.layer           = 3;

    ParticleEmitter emitter;
    emitter.create(settings, 1000, 10);
    for (int frame = 0; frame < 60; ++frame) emitter.update(1.0f / 60.0f);

    SpriteBatch batch;
    emitter.draw(batch);
    REQUIRE_EQ(batch.queued(), emitter.alive());

    // Looking, not counting. A mutation that drew every particle at the origin
    // or from the wrong texture passes a count and fails this.
    const std::span<const Sprite> queued = batch.queued_sprites();
    for (size_t i = 0; i < queued.size(); ++i) {
        CHECK(queued[i].texture == &texture);
        CHECK_EQ(queued[i].layer, 3);
        CHECK_EQ(queued[i].centre.x, emitter.particles()[i].position.x);
        CHECK_EQ(queued[i].centre.y, emitter.particles()[i].position.y);
    }
}

D1_TEST(changing_the_settings_affects_the_particles_born_afterwards) {
    EmitterSettings settings = inert_settings();
    settings.rate            = 60.0f;
    settings.size            = { 5.0f, 5.0f };

    ParticleEmitter emitter;
    emitter.create(settings, 500, 11);
    for (int frame = 0; frame < 10; ++frame) emitter.update(1.0f / 60.0f);
    const size_t first_batch = emitter.alive();
    REQUIRE(first_batch > size_t(0));

    emitter.settings().size = { 50.0f, 50.0f };
    for (int frame = 0; frame < 10; ++frame) emitter.update(1.0f / 60.0f);

    int small = 0, large = 0;
    for (const Particle& p : emitter.particles()) {
        if (p.size == 5.0f) ++small;
        if (p.size == 50.0f) ++large;
    }
    CHECK_EQ(static_cast<size_t>(small), first_batch);
    CHECK_GT(large, 0);
}

// ---------------------------------------------------------------------------
// The ready-made settings

D1_TEST(every_preset_is_usable_and_says_what_it_needs) {
    struct Named {
        const char*     name;
        EmitterSettings settings;
    };
    const Named presets[] = {
        { "fire", d1::render2d::fire_settings() },
        { "smoke", d1::render2d::smoke_settings() },
        { "spark", d1::render2d::spark_settings() },
        { "explosion", d1::render2d::explosion_settings() },
        { "rain", d1::render2d::rain_settings(800.0f) },
    };

    for (const Named& preset : presets) {
        // Every one of them has to have a colour track, since that is where
        // their alpha lives — a preset with an empty one would be a solid
        // rectangle that never fades.
        CHECK(!preset.settings.colour_over_life.empty());
        CHECK_GE(preset.settings.lifetime.min, 0.0f);
        CHECK_LE(preset.settings.lifetime.min, preset.settings.lifetime.max);
        CHECK_GE(preset.settings.size.min, 0.0f);
        CHECK_GE(preset.settings.drag, 0.0f);

        // And each actually runs, without a texture — the sprites are dropped
        // by the batch, but the simulation is what is being checked.
        ParticleEmitter emitter;
        emitter.create(preset.settings, 2000, 99);
        emitter.burst(50);
        for (int frame = 0; frame < 180; ++frame) emitter.update(1.0f / 60.0f);
        CHECK_LE(emitter.alive(), emitter.capacity());
    }
}

D1_TEST(the_fire_preset_flashes_rather_than_only_fading) {
    // The property that a from/to pair cannot express, checked on the settings
    // that are meant to demonstrate it.
    const EmitterSettings settings = d1::render2d::fire_settings();

    Particle particle;
    particle.size     = 10.0f;
    particle.lifetime = 1.0f;

    particle.age              = 0.0f;
    const float at_birth      = particle_sprite(particle, settings).colour.w;
    particle.age              = 0.12f;
    const float at_the_peak   = particle_sprite(particle, settings).colour.w;
    particle.age              = 0.999f;
    const float at_the_end    = particle_sprite(particle, settings).colour.w;

    CHECK_LT(at_birth, 0.01f);
    CHECK_GT(at_the_peak, 0.99f);
    CHECK_LT(at_the_end, 0.02f);

    // And shrinks on the way, which is the size track doing its half.
    particle.age                = 0.0f;
    const float size_at_birth   = particle_sprite(particle, settings).size.y;
    particle.age                = 0.999f;
    const float size_at_the_end = particle_sprite(particle, settings).size.y;
    CHECK_LT(size_at_the_end, size_at_birth);
}

// ---------------------------------------------------------------------------
// The holes mutation testing found
//
// Three mutations to the emitter escaped the first round. All three are closed
// here, and one of them is the most interesting number in the step.

D1_TEST(a_birth_fraction_never_leaves_the_frame_it_was_born_in) {
    // The saturate() in emit_fraction looked like it could not fire: the k-th
    // particle comes due at (k - before) / growth, and emit_count guarantees
    // that is at most 1. In exact arithmetic it is. In float it is not —
    // measured over 2.24 *billion* emissions driven through emit_count, the
    // unsaturated value reaches **1.000000119**, one ulp past the end of the
    // frame. Without the clamp a particle is placed a hair beyond where the
    // emitter actually is, by extrapolating the lerp.
    CHECK_LE(emit_fraction(0.0f, 1.0f, 0.99999994f, 0), 1.0f);
    CHECK_LE(emit_fraction(0.0f, 2.0f, 0.49999997f, 0), 1.0f);

    // And it is a public function, so it has to survive being called with
    // anything at all rather than only with what emit_count produces.
    for (float before : { -5.0f, 0.0f, 0.5f, 0.999f, 3.0f }) {
        for (int index : { 0, 1, 7, 1000 }) {
            const float f = emit_fraction(before, 100.0f, 1.0f / 60.0f, index);
            CHECK_GE(f, 0.0f);
            CHECK_LE(f, 1.0f);
            CHECK(std::isfinite(f));
        }
    }
}

D1_TEST(a_nan_rate_or_frame_time_leaves_the_accumulator_alone) {
    // Spelled !(rate > 0) rather than rate <= 0 precisely for this: a NaN
    // compares false against everything, so `rate <= 0` lets it through and the
    // accumulator becomes NaN for the rest of the run.
    const float nan_value = std::numeric_limits<float>::quiet_NaN();

    float accumulator = 0.25f;
    CHECK_EQ(emit_count(accumulator, nan_value, 1.0f / 60.0f, 100).emitted, 0);
    CHECK_EQ(accumulator, 0.25f);
    CHECK(std::isfinite(accumulator));

    CHECK_EQ(emit_count(accumulator, 100.0f, nan_value, 100).emitted, 0);
    CHECK_EQ(accumulator, 0.25f);
    CHECK(std::isfinite(accumulator));

    // An infinity is the other way the same guard can be got wrong.
    const float infinity = std::numeric_limits<float>::infinity();
    const EmitBatch batch = emit_count(accumulator, infinity, 1.0f / 60.0f, 16);
    CHECK_LE(batch.emitted, 16);
    CHECK(std::isfinite(accumulator));
    CHECK_LT(accumulator, 1.0f);

    // And whatever happened, the emitter carries on working afterwards.
    accumulator = 0.0f;
    CHECK_EQ(emit_count(accumulator, 120.0f, 1.0f / 60.0f, 100).emitted, 2);
}

D1_TEST(a_particle_with_no_age_and_no_lifetime_is_still_a_number) {
    // The earlier test set age to 100 before setting lifetime to 0, so it was
    // asking 100/0, which is an infinity and saturates to 1. The case that
    // actually needs the guard is 0/0, which is a NaN and saturates to a NaN.
    Particle particle;
    particle.age      = 0.0f;
    particle.lifetime = 0.0f;

    CHECK(std::isfinite(particle.life_fraction()));
    CHECK_EQ(particle.life_fraction(), 1.0f);

    // And the sprite it becomes reads a real colour off the end of its tracks
    // rather than a NaN that would poison the vertex buffer.
    EmitterSettings settings = d1::render2d::fire_settings();
    const Sprite    sprite   = particle_sprite(particle, settings);
    CHECK(std::isfinite(sprite.size.x));
    CHECK(std::isfinite(sprite.size.y));
    CHECK(std::isfinite(sprite.colour.w));
}
