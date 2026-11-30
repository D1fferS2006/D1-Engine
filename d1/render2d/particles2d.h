// d1/render2d/particles2d.h
//
// What it does: fire, smoke, sparks, rain, dust and explosions. An emitter
// makes particles at a rate, moves them under gravity and drag, fades and
// grows and colours them over their lives, and queues each one as a sprite.
//
// Why it exists: a particle is nothing on its own — a quad with a position and
// an age. What makes a particle *system* is the bookkeeping around a thousand
// of them, and that bookkeeping has a handful of places where the obvious
// answer is measurably wrong. This file is mostly those places.
//
// **It is made almost entirely of earlier steps.** [SpriteBatch](sprite_batch.h)
// draws them, [TextureAtlas](texture_atlas.h) holds their images,
// [math/Track](../math/track.h) says what a value does over a life,
// [core/Random](../core/random.h) makes them differ, and
// `gfx::BlendMode::Additive` is what makes a spark look hot. The only genuinely
// new code is the emission clock and the motion.
//
// ---------------------------------------------------------------------------
// The four things the measurements decided, each against a first guess
//
// **1. A rate is a carried accumulator, not a multiply.** The obvious
// `int(rate * dt)` emits *nothing at all* for any rate below the frame rate:
// 59 particles a second at 60 fps is `int(0.983)`, which is zero, forever. It
// is still 4% short at 1000/s. So the fraction is carried between frames.
//
// **2. A particle is born where it was due, not where the frame ended.** Every
// particle born this frame starting at the emitter's end-of-frame position is
// the cheap answer, and on a moving emitter it makes beads rather than a
// stream. Measured on an emitter moving 300 px/s: at 120 particles a second
// the gaps between neighbours should all be 2.50 px and instead alternate
// 0 and 5; at 45 a second, where only some frames emit at all, they alternate
// 5 and 10 against an ideal 6.67 — a third of the spacing, jittering at frame
// rate. Placing each particle at the fraction of the frame it actually came
// due, and ageing it by the rest of the frame, makes every gap exactly right
// (standard deviation 0.00 at every rate tried).
//
// **3. Drag is an exponential, and it is worked out once per frame.** The
// familiar `v *= (1 - drag * dt)` is frame-rate dependent — 4.1% short at
// 30 fps against 0.5% at 240 — and worse, it *reverses* the velocity whenever
// `drag * dt > 1`, so an emitter that looks right at 60 fps throws its
// particles backwards at 30. The closed form of `dv/dt = g - k*v` is exact at
// every frame rate (0.00% error at 30 fps, measured against the analytic
// answer rather than against itself). Its exponential costs nothing per
// particle because drag and dt are the same for every particle in the emitter:
// 0.9982 ms against 0.9751 ms for 200,000 particles, which is the difference
// between calling it 200,000 times and once.
//
// **4. A particle lives in a flat vector and is removed by swapping.** This is
// what the rest of the engine does, and the number that looked like a reason
// not to turned out to be measuring the wrong thing. Swap-removal leaves 49%
// of neighbouring particles out of birth order, which sounds alarming for
// alpha blending — but a *static* wrong order is invisible, since nobody knows
// which spark should have been on top. What would be visible is order that
// **changes between frames**, and that is 0.06% of pairs per frame (worst
// 0.45%). Against that, keeping birth order exactly costs +130%, and a pool
// with a free list costs +140% and buys stable indices that nothing wants.
// Additive blending is commutative, so for the glowing half of the effects the
// order cannot matter at all.
//
// ---------------------------------------------------------------------------
// What it costs
//
// Measured in release on this machine: 546 million particle-updates a second,
// so 100,000 particles are **0.18 ms**, or 1.1% of a 60 fps frame. Building
// their sprites is the larger half at 0.88 ms. A CPU emitter feeding
// SpriteBatch is therefore nowhere near embarrassing, and the compute-shader
// version the stack leaves room for has no case yet — the same rule as the
// octree in step 10b and the mapped vertex ring in step 11: the number to beat
// is written down.
//
// ---------------------------------------------------------------------------
// How to use it
//
//     ParticleEmitter fire;
//     fire.create({ .rate = 120.0f,
//                   .lifetime = { 0.6f, 1.1f },
//                   .speed = { 40.0f, 90.0f },
//                   .size = { 10.0f, 18.0f },
//                   .direction = -half_pi, .spread = 0.6f,
//                   .gravity = { 0.0f, -30.0f },
//                   .drag = 1.5f,
//                   .size_over_life = from_to_track(1.0f, 0.2f),
//                   .texture = &spark_texture,
//                   .blend = gfx::BlendMode::Additive }, 2000);
//
// The fields must appear in the order the struct declares them — that is what
// C++20 designated initializers require, and leaving one out is fine while
// putting one early is an error.
//
//     // ... each frame:
//     fire.set_position(torch_position);
//     fire.update(dt);
//     fire.draw(batch);
//     batch.flush(view_projection, fire.blend());
//
// **Blend mode is a field here and an argument to flush(), because SpriteBatch
// takes it per flush.** An emitter therefore *declares* what it wants and the
// caller groups by it: queue every alpha emitter, flush, queue every additive
// one, flush again. That is the same trade SpriteBatch already explains —
// changing blend mid-run would mean a draw call per change — and hiding it
// here would hide it from the one place that can do anything about it.
//
// How it connects: needs core/Random, math/Track and render2d/SpriteBatch, and
// nothing else. **No OpenGL of its own** — it queues sprites and someone else
// draws them — so all of it, emission clock and motion included, tests with no
// window, the same split that keeps a keyboard out of the camera controllers.

#pragma once

#include "d1/core/random.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/texture.h"
#include "d1/math/scalar.h"
#include "d1/math/track.h"
#include "d1/math/vec.h"
#include "d1/render2d/sprite_batch.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace d1::render2d {

// An emitter may not be bigger than this. It exists to bound one cast: the
// emission accumulator is a float and is converted to an int, and a long frame
// times an absurd rate can put that past what an int holds — which is
// undefined behaviour rather than a merely large number, and is exactly the
// hole step 14 found and the float-cast-overflow sanitizer now catches.
inline constexpr int max_emitter_capacity = 1 << 20;

// Where a new particle starts, relative to the emitter's position.
enum class EmitShape {
    // Everything from one place. The default, and what a spark shower wants.
    Point,
    // Anywhere inside a disc of radius `shape_size.x`. Sampled as
    // `radius * sqrt(u)`, not `u * radius` — the naive one puts 2.2x too many
    // points in the middle ring and 0.52x too few at the rim, which reads as a
    // bright core nobody asked for.
    Circle,
    // On the rim of that disc, exactly.
    Ring,
    // Anywhere in a rectangle of half-extents `shape_size`. Rain, falling ash.
    Rect,
    // Along a line of half-length `shape_size.x`, turned by `shape_angle`.
    Line,
};

// A number picked at random between two ends. Both the same is a constant, and
// costs no draw from the generator — which also means an emitter with no
// randomness at all consumes its seed identically every run.
struct Range {
    float min = 0.0f;
    float max = 0.0f;

    float pick(Random& rng) const { return min == max ? min : rng.range(min, max); }
};

// One particle. Public, and plain: a game that wants to do something the
// emitter does not — draw a trail, test one against a wall — can read them.
struct Particle {
    Vec2 position{ 0.0f, 0.0f };
    Vec2 velocity{ 0.0f, 0.0f };

    float age      = 0.0f;
    float lifetime = 1.0f;

    float rotation = 0.0f;
    float spin     = 0.0f;   // radians a second

    // The random draw made at birth. The size track scales it, so a track is
    // a shape and this is how big this particular particle is.
    float size = 1.0f;

    // The random draw made at birth, multiplied with the colour track. White
    // leaves the track alone.
    Vec4 tint{ 1.0f, 1.0f, 1.0f, 1.0f };

    // How far through its life, 0..1. A lifetime of zero reports 1 rather than
    // dividing by it: something with no life left is at the end of it.
    float life_fraction() const { return lifetime > 0.0f ? saturate(age / lifetime) : 1.0f; }
};

// What an emitter is, as data. Designated initializers make this readable at a
// call site, which is why it is a struct of public fields rather than an
// object with forty setters — the same reasoning as Sprite and ShapeStyle.
struct EmitterSettings {
    // ----------------------------------------------------------------- where
    EmitShape shape = EmitShape::Point;

    // Circle and Ring read the radius from x; Rect reads half-extents from
    // both; Line reads a half-length from x. Point reads neither.
    Vec2  shape_size{ 0.0f, 0.0f };
    float shape_angle = 0.0f;  // radians, turns Line and Rect

    // ------------------------------------------------------------- how often
    // Particles a second. Fractions work and are carried between frames.
    float rate = 100.0f;

    // ------------------------------------------------ what each one is given
    Range lifetime{ 1.0f, 1.0f };   // seconds
    Range speed{ 0.0f, 0.0f };      // units a second, along the direction below
    Range size{ 8.0f, 8.0f };       // the sprite's height at birth

    // Width as a fraction of that height. 1 is square, which is what a round
    // blob wants; 0.12 is the streak a raindrop is. Kept out of `size` so the
    // random draw stays one number per particle.
    float aspect = 1.0f;
    Range spin{ 0.0f, 0.0f };       // radians a second
    Range start_rotation{ 0.0f, 0.0f };

    // The middle of the arc velocities are drawn from, and how wide it is.
    // A full turn (`tau`) is an explosion; zero is a jet.
    float direction = 0.0f;
    float spread    = tau;

    // Aim each particle away from the emitter's centre instead of along
    // `direction` — which is what makes Circle and Ring worth having, since a
    // ring of particles all moving the same way is just a moving ring.
    // `spread` still jitters the result. Ignored for Point, where there is no
    // outward to speak of.
    bool radial_velocity = false;

    // Multiplied with the colour track. Leave it white unless per-particle
    // variation is wanted.
    Vec4 tint{ 1.0f, 1.0f, 1.0f, 1.0f };

    // ---------------------------------------------------------------- forces
    Vec2 gravity{ 0.0f, 0.0f };

    // Per second. Zero is no drag at all and takes the cheaper path; above
    // zero, velocity decays toward `gravity / drag` exactly, at any frame rate.
    float drag = 0.0f;

    // ------------------------------------------------------- over their lives
    // Both are read at `age / lifetime`. An **empty** track means "leave this
    // alone" rather than "set it to zero", so settings that only want a fade
    // can leave the other one unset.
    Track<float> size_over_life{};    // multiplies the size drawn at birth
    Track<Vec4>  colour_over_life{};  // multiplies the tint drawn at birth

    // ------------------------------------------------------------- drawn as
    const gfx::Texture2D* texture = nullptr;
    Vec4                  uv_rect{ 0.0f, 0.0f, 1.0f, 1.0f };
    int                   layer = 0;

    // Declared here, applied by whoever calls SpriteBatch::flush() — see the
    // note at the top of the file.
    gfx::BlendMode blend = gfx::BlendMode::Alpha;
};

// ---------------------------------------------------------------------------
// The decisions, as plain functions over plain data. No emitter, no state, no
// window — so the awkward parts are tested directly rather than through a
// running system.

// How many whole particles came due this frame.
struct EmitBatch {
    int emitted = 0;
    // Came due and did not fit, because the emitter is full. Counted rather
    // than carried: a 250 ms hitch at 2000/s is 500 particles at one instant,
    // and paying the backlog into the next frame turns one lump into two.
    int dropped = 0;
};

// Advances `accumulator` by `rate * dt` and takes the whole particles out of
// it, leaving the fraction behind. `room` is how many the caller can accept.
EmitBatch emit_count(float& accumulator, float rate, float dt, int room);

// Where inside the frame the `index`-th particle of this batch came due, as
// 0..1, given what the accumulator held *before* the frame. This is what makes
// a moving emitter draw a line rather than a row of beads.
float emit_fraction(float accumulator_before, float rate, float dt, int index);

// The part of a step that every particle in an emitter shares, worked out once
// a frame — which is where the exponential goes.
struct MotionStep {
    float dt = 0.0f;
    Vec2  gravity{ 0.0f, 0.0f };
    float drag = 0.0f;
    Vec2  terminal{ 0.0f, 0.0f };  // gravity / drag: the velocity drag settles at
    float decay = 1.0f;            // exp(-drag * dt)
};

MotionStep motion_step(Vec2 gravity, float drag, float dt);

// One step of motion. Exact for constant gravity, with drag or without.
void advance_particle(Particle& particle, const MotionStep& step);

// Draws one particle's starting state out of the settings. Its `position`
// comes back **relative to the emitter** — the offset within the shape — so
// that this function needs to know nothing about where the emitter is, and can
// be checked against a shape rather than against a scene.
Particle spawn_particle(const EmitterSettings& settings, Random& rng);

// What a particle looks like right now. Reads both tracks at its life
// fraction; an empty track leaves its property alone.
Sprite particle_sprite(const Particle& particle, const EmitterSettings& settings);

// ---------------------------------------------------------------------------

class ParticleEmitter {
public:
    ParticleEmitter() = default;

    // Allocates once and never again: `capacity` is a hard ceiling, and
    // particles that come due when it is full are dropped and counted rather
    // than growing the vector inside a frame. Clamped to
    // max_emitter_capacity. The seed is what makes a run repeatable.
    void create(const EmitterSettings& settings, int capacity = 1024,
                std::uint64_t seed = 0x9e3779b97f4a7c15ULL);

    bool ok() const { return capacity_ > 0; }

    // Mutable on purpose: a debug panel's sliders drive these directly, and
    // changing one mid-flight affects the particles born after it, which is
    // what you want while tuning an effect.
    EmitterSettings&       settings() { return settings_; }
    const EmitterSettings& settings() const { return settings_; }

    gfx::BlendMode blend() const { return settings_.blend; }

    // Moves the emitter. The path from the previous position to this one is
    // what this frame's particles are spread along, so a fast-moving emitter
    // draws a line rather than a row of clumps.
    void set_position(Vec2 position) { position_ = position; }
    Vec2 position() const { return position_; }

    // Moves it without drawing a line between here and there — for a teleport,
    // a camera cut, or the first placement before anything is emitted.
    void warp_to(Vec2 position) { position_ = previous_position_ = position; }

    void set_emitting(bool on) { emitting_ = on; }
    bool emitting() const { return emitting_; }

    // Emits `count` at once, wherever the emitter is now, on top of whatever
    // the rate is doing. An explosion is a burst with `emitting` off.
    void burst(int count);

    // Ages everything, removes what died, and emits what came due.
    void update(float dt);

    // Queues one sprite per living particle. Does no GL work and does not
    // flush — see the blend-mode note at the top.
    void draw(SpriteBatch& batch) const;

    // Kills everything now, and forgets the emission fraction so the next
    // update starts clean.
    void clear();

    size_t alive() const { return particles_.size(); }
    size_t capacity() const { return capacity_; }

    // How many have been refused since create() or reset_counters(), because
    // the emitter was full when they came due. A number that keeps climbing
    // means the capacity is too small for the rate and lifetime — which is
    // `rate * lifetime.max` particles at the steady state.
    size_t dropped() const { return dropped_; }
    void   reset_counters() { dropped_ = 0; }

    // What is actually alive, for a test or a game that wants to do something
    // the emitter does not. Same reasoning as SpriteBatch::queued_sprites():
    // counting what a system produced is not the same as looking at it, and
    // the difference is a whole class of tests that cannot fail.
    std::span<const Particle> particles() const { return { particles_.data(), particles_.size() }; }

    // The generator, so an example can show that the same seed gives the same
    // effect twice.
    void reseed(std::uint64_t seed) { rng_.seed_with(seed); }

private:
    // Puts one particle in, if there is room. `birth_fraction` is how far
    // through the frame it came due: 1 means right now, 0 means at the start
    // of the frame, in which case it is placed back along the emitter's path
    // and given the rest of the frame's motion.
    void spawn_one(float birth_fraction, const MotionStep& step);

    EmitterSettings       settings_;
    std::vector<Particle> particles_;
    Random                rng_;

    Vec2 position_{ 0.0f, 0.0f };
    Vec2 previous_position_{ 0.0f, 0.0f };

    float  accumulator_ = 0.0f;
    size_t capacity_    = 0;
    size_t dropped_     = 0;
    bool   emitting_    = true;
};

// ---------------------------------------------------------------------------
// Ready-made settings, because the point of the file is that a game gets fire
// without deriving fire. Each one is an ordinary EmitterSettings afterwards —
// copy it and change what you like. They assume a soft round blob of a texture,
// which is what examples/16_particles draws in code.

EmitterSettings fire_settings();
EmitterSettings smoke_settings();
EmitterSettings spark_settings();
EmitterSettings explosion_settings();
EmitterSettings rain_settings(float width);

}  // namespace d1::render2d
