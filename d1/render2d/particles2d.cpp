#include "d1/render2d/particles2d.h"

#include <cmath>

namespace d1::render2d {

// ---------------------------------------------------------------------------
// The emission clock

EmitBatch emit_count(float& accumulator, float rate, float dt, int room) {
    EmitBatch batch;
    if (room < 0) room = 0;
    if (room > max_emitter_capacity) room = max_emitter_capacity;

    // Spelled as !(x > 0) rather than x <= 0 so that a NaN rate or a NaN frame
    // time leaves without touching the accumulator, instead of poisoning it.
    if (!(rate > 0.0f) || !(dt > 0.0f)) return batch;

    accumulator += rate * dt;
    if (!(accumulator > 0.0f)) {
        accumulator = 0.0f;
        return batch;
    }

    // Bounded *before* the whole part is taken off it. An infinite rate — or
    // one merely enormous — makes `due` infinite too, and `inf - inf` is a NaN
    // that poisons the accumulator for the rest of the run, so every later
    // frame emits nothing. Found by a test written to close a mutation escape,
    // which is the second bug this file's guards have turned up rather than
    // the first.
    if (accumulator > static_cast<float>(max_emitter_capacity))
        accumulator = static_cast<float>(max_emitter_capacity);

    // floor() first, and the cast only after the value has been bounded by
    // `room`. A long frame times a large rate is easily past what an int holds,
    // and that conversion is undefined rather than merely large.
    const float due = std::floor(accumulator);

    // Whatever is left is the fraction, and only the fraction. Whole particles
    // that did not fit are dropped here rather than carried: paying a hitch's
    // backlog into the next frame turns one lump into two.
    accumulator -= due;

    const float fitted = min(due, static_cast<float>(room));
    batch.emitted      = static_cast<int>(fitted);
    batch.dropped      = static_cast<int>(min(due - fitted, static_cast<float>(max_emitter_capacity)));
    return batch;
}

float emit_fraction(float accumulator_before, float rate, float dt, int index) {
    const float growth = rate * dt;

    // Nothing grew, so nothing came due inside the frame; whatever is being
    // asked about belongs at the end of it.
    if (!(growth > 0.0f)) return 1.0f;

    // The k-th whole particle of the frame comes due when
    //   accumulator_before + growth * f = k,
    // and emit_count guarantees accumulator_before is a fraction below 1, so
    // the k-th is simply index + 1.
    return saturate((static_cast<float>(index) + 1.0f - accumulator_before) / growth);
}

// ---------------------------------------------------------------------------
// Motion

MotionStep motion_step(Vec2 gravity, float drag, float dt) {
    MotionStep step;
    step.dt      = dt;
    step.gravity = gravity;
    step.drag    = drag > 0.0f ? drag : 0.0f;

    if (step.drag > 0.0f) {
        step.terminal = gravity / step.drag;
        step.decay    = std::exp(-step.drag * dt);
    }
    return step;
}

void advance_particle(Particle& particle, const MotionStep& step) {
    particle.age += step.dt;

    if (step.drag > 0.0f) {
        // dv/dt = g - k*v has a closed form, so it is solved rather than
        // stepped: velocity decays toward terminal, and the position integral
        // of that decay is exact too. Both are right at any dt, which is what
        // makes an effect look the same at 30 fps and at 240.
        const Vec2 offset = particle.velocity - step.terminal;
        particle.position += step.terminal * step.dt + offset * ((1.0f - step.decay) / step.drag);
        particle.velocity = step.terminal + offset * step.decay;
    } else {
        // No drag: constant acceleration, which also has an exact answer, and
        // the half-dt-squared term is what keeps it exact rather than close.
        particle.position += particle.velocity * step.dt + step.gravity * (0.5f * step.dt * step.dt);
        particle.velocity += step.gravity * step.dt;
    }

    particle.rotation += particle.spin * step.dt;
}

// ---------------------------------------------------------------------------
// Birth

Particle spawn_particle(const EmitterSettings& settings, Random& rng) {
    Particle particle;

    Vec2 offset{ 0.0f, 0.0f };
    switch (settings.shape) {
        case EmitShape::Point:
            break;

        case EmitShape::Circle: {
            const float angle = rng.range(0.0f, tau);
            // sqrt() is what spreads them evenly over the *area*. Without it
            // 2.2x too many land in the middle fifth and half as many at the
            // rim, which reads as a bright core nobody asked for.
            const float radius = settings.shape_size.x * std::sqrt(rng.next_float());
            offset             = { std::cos(angle) * radius, std::sin(angle) * radius };
            break;
        }

        case EmitShape::Ring: {
            const float angle = rng.range(0.0f, tau);
            offset = { std::cos(angle) * settings.shape_size.x,
                       std::sin(angle) * settings.shape_size.x };
            break;
        }

        case EmitShape::Rect:
            offset = { rng.range(-settings.shape_size.x, settings.shape_size.x),
                       rng.range(-settings.shape_size.y, settings.shape_size.y) };
            break;

        case EmitShape::Line: {
            const float along = rng.range(-settings.shape_size.x, settings.shape_size.x);
            offset            = { along, 0.0f };
            break;
        }
    }

    // Turning the offset is done once for every shape rather than inside the
    // two cases that need it. A disc and a ring are symmetric, so it changes
    // nothing for them, and one path is easier to be sure of than three.
    if (settings.shape_angle != 0.0f) {
        const float c = std::cos(settings.shape_angle);
        const float s = std::sin(settings.shape_angle);
        offset        = { offset.x * c - offset.y * s, offset.x * s + offset.y * c };
    }

    // Aim away from the middle, when asked and when there is a middle to aim
    // away from. A particle that landed exactly on the centre has no outward
    // direction, so it falls back to the named one rather than to atan2(0, 0).
    const bool  radial = settings.radial_velocity && (offset.x != 0.0f || offset.y != 0.0f);
    const float base   = radial ? std::atan2(offset.y, offset.x) : settings.direction;

    const float angle = base + rng.range(-settings.spread * 0.5f, settings.spread * 0.5f);
    const float speed = settings.speed.pick(rng);

    particle.position = offset;
    particle.velocity = { std::cos(angle) * speed, std::sin(angle) * speed };
    particle.age      = 0.0f;
    particle.lifetime = max(settings.lifetime.pick(rng), 0.0f);
    particle.size     = settings.size.pick(rng);
    particle.spin     = settings.spin.pick(rng);
    particle.rotation = settings.start_rotation.pick(rng);
    particle.tint     = settings.tint;
    return particle;
}

Sprite particle_sprite(const Particle& particle, const EmitterSettings& settings) {
    const float t = particle.life_fraction();

    float height = particle.size;
    if (!settings.size_over_life.empty()) height *= settings.size_over_life.at(t);

    Vec4 colour = particle.tint;
    if (!settings.colour_over_life.empty()) {
        const Vec4 over = settings.colour_over_life.at(t);
        colour = { colour.x * over.x, colour.y * over.y, colour.z * over.z, colour.w * over.w };
    }

    return Sprite{ .texture  = settings.texture,
                   .centre   = particle.position,
                   .size     = { height * settings.aspect, height },
                   .uv_rect  = settings.uv_rect,
                   .colour   = colour,
                   .rotation = particle.rotation,
                   .layer    = settings.layer };
}

// ---------------------------------------------------------------------------
// The emitter

void ParticleEmitter::create(const EmitterSettings& settings, int capacity, std::uint64_t seed) {
    settings_ = settings;

    if (capacity < 1) capacity = 1;
    if (capacity > max_emitter_capacity) capacity = max_emitter_capacity;
    capacity_ = static_cast<size_t>(capacity);

    particles_.clear();
    particles_.reserve(capacity_);

    rng_.seed_with(seed);
    accumulator_ = 0.0f;
    dropped_     = 0;
    emitting_    = true;
}

void ParticleEmitter::spawn_one(float birth_fraction, const MotionStep& step) {
    if (particles_.size() >= capacity_) {
        ++dropped_;
        return;
    }

    Particle particle = spawn_particle(settings_, rng_);

    // spawn_particle answers in the emitter's own space, so this is where the
    // emitter's position is added — and where a particle lands somewhere along
    // the path walked since the last frame rather than at the end of it.
    particle.position += lerp(previous_position_, position_, birth_fraction);
    particles_.push_back(particle);

    // The rest of the frame it was born into. Without this a particle emitted
    // early in a long frame sits still until the next one, which is the other
    // half of the beading that birth placement fixes.
    const float rest = (1.0f - birth_fraction) * step.dt;
    if (rest > 0.0f) advance_particle(particles_.back(), motion_step(step.gravity, step.drag, rest));

    // It can be born already over: a lifetime of zero, or one shorter than the
    // part of the frame it was given. Taking it out here rather than leaving it
    // for the next update is what keeps "a zero lifetime draws nothing" true.
    if (particles_.back().age >= particles_.back().lifetime) particles_.pop_back();
}

void ParticleEmitter::burst(int count) {
    if (!ok() || count <= 0) return;
    if (count > max_emitter_capacity) count = max_emitter_capacity;

    // A burst happens at an instant, so there is no interval to spread it
    // along: every particle starts where the emitter is now, and none of them
    // gets part of a frame's motion.
    const MotionStep instant = motion_step(settings_.gravity, settings_.drag, 0.0f);
    for (int i = 0; i < count; ++i) spawn_one(1.0f, instant);
}

void ParticleEmitter::update(float dt) {
    if (!ok()) return;

    // A paused frame still moves the emitter, or the next frame would spread
    // its particles along a path that was never walked.
    if (!(dt > 0.0f)) {
        previous_position_ = position_;
        return;
    }

    const MotionStep step = motion_step(settings_.gravity, settings_.drag, dt);

    for (size_t i = 0; i < particles_.size();) {
        advance_particle(particles_[i], step);
        if (particles_[i].age >= particles_[i].lifetime) {
            particles_[i] = particles_.back();
            particles_.pop_back();
        } else {
            ++i;
        }
    }

    if (emitting_) {
        // Read before emit_count advances it: the fractions below are measured
        // from where the accumulator started the frame.
        const float     before = accumulator_;
        const int       room   = static_cast<int>(capacity_ - particles_.size());
        const EmitBatch batch  = emit_count(accumulator_, settings_.rate, dt, room);

        dropped_ += static_cast<size_t>(batch.dropped);

        for (int i = 0; i < batch.emitted; ++i)
            spawn_one(emit_fraction(before, settings_.rate, dt, i), step);
    }

    previous_position_ = position_;
}

void ParticleEmitter::draw(SpriteBatch& batch) const {
    for (const Particle& particle : particles_) batch.draw(particle_sprite(particle, settings_));
}

void ParticleEmitter::clear() {
    particles_.clear();
    accumulator_ = 0.0f;
}

// ---------------------------------------------------------------------------
// The ready-made settings
//
// All of these are written for ortho_2d(), whose y points **down** — so "up"
// is a negative y, and rain falls toward +y. Through a y-up camera instead,
// negate `direction` and `gravity.y`.

EmitterSettings fire_settings() {
    EmitterSettings settings;
    settings.rate      = 110.0f;
    settings.lifetime  = { 0.6f, 1.1f };
    settings.speed     = { 110.0f, 210.0f };
    settings.size      = { 20.0f, 38.0f };
    settings.direction = -half_pi;
    settings.spread    = 0.5f;
    settings.gravity   = { 0.0f, -60.0f };   // a flame is buoyant
    settings.drag      = 1.5f;
    settings.blend     = gfx::BlendMode::Additive;

    settings.size_over_life = from_to_track(1.0f, 0.3f, Easing::InQuad);

    // The flash B1 proved two values cannot do: transparent, then bright, then
    // out. Four stops, which is why four is the limit rather than two.
    settings.colour_over_life.add(0.00f, { 1.00f, 0.95f, 0.60f, 0.00f }, Easing::OutQuad);
    settings.colour_over_life.add(0.12f, { 1.00f, 0.78f, 0.28f, 1.00f }, Easing::InQuad);
    settings.colour_over_life.add(0.55f, { 0.95f, 0.32f, 0.08f, 0.70f });
    settings.colour_over_life.add(1.00f, { 0.35f, 0.06f, 0.03f, 0.00f });
    return settings;
}

EmitterSettings smoke_settings() {
    EmitterSettings settings;
    settings.rate      = 30.0f;
    settings.lifetime  = { 1.8f, 3.0f };
    settings.speed     = { 70.0f, 140.0f };
    settings.size      = { 26.0f, 44.0f };
    settings.spin      = { -0.7f, 0.7f };
    settings.direction = -half_pi;
    settings.spread    = 0.7f;
    settings.gravity   = { 0.0f, -40.0f };
    settings.drag      = 0.6f;
    settings.blend     = gfx::BlendMode::Alpha;

    settings.size_over_life = from_to_track(0.55f, 2.4f, Easing::OutQuad);

    settings.colour_over_life.add(0.00f, { 0.62f, 0.62f, 0.66f, 0.00f }, Easing::OutQuad);
    settings.colour_over_life.add(0.20f, { 0.55f, 0.55f, 0.60f, 0.42f });
    settings.colour_over_life.add(1.00f, { 0.30f, 0.30f, 0.34f, 0.00f });
    return settings;
}

EmitterSettings spark_settings() {
    EmitterSettings settings;
    settings.rate      = 150.0f;
    settings.lifetime  = { 0.4f, 0.9f };
    settings.speed     = { 200.0f, 460.0f };
    settings.size      = { 4.0f, 9.0f };
    settings.direction = -half_pi;
    settings.spread    = 1.3f;
    settings.gravity   = { 0.0f, 900.0f };
    settings.drag      = 0.5f;
    settings.blend     = gfx::BlendMode::Additive;

    settings.size_over_life = from_to_track(1.0f, 0.15f);

    settings.colour_over_life.add(0.00f, { 1.00f, 1.00f, 0.92f, 1.00f }, Easing::OutQuad);
    settings.colour_over_life.add(0.35f, { 1.00f, 0.62f, 0.16f, 0.95f });
    settings.colour_over_life.add(1.00f, { 0.60f, 0.15f, 0.03f, 0.00f });
    return settings;
}

EmitterSettings explosion_settings() {
    EmitterSettings settings;
    // A rate of nothing: an explosion is a burst, and burst() works whether or
    // not the emitter is otherwise emitting.
    settings.rate      = 0.0f;
    settings.lifetime  = { 0.4f, 1.0f };
    settings.speed     = { 220.0f, 620.0f };
    settings.size      = { 16.0f, 36.0f };
    settings.spread    = tau;
    settings.gravity   = { 0.0f, 260.0f };
    settings.drag      = 2.6f;
    settings.blend     = gfx::BlendMode::Additive;

    settings.size_over_life = from_to_track(0.5f, 2.2f, Easing::OutQuad);

    settings.colour_over_life.add(0.00f, { 1.00f, 1.00f, 0.92f, 1.00f }, Easing::OutQuad);
    settings.colour_over_life.add(0.18f, { 1.00f, 0.82f, 0.35f, 1.00f });
    settings.colour_over_life.add(0.50f, { 0.95f, 0.35f, 0.08f, 0.80f });
    settings.colour_over_life.add(1.00f, { 0.30f, 0.06f, 0.03f, 0.00f });
    return settings;
}

EmitterSettings rain_settings(float width) {
    EmitterSettings settings;
    settings.shape      = EmitShape::Rect;
    settings.shape_size = { width * 0.5f, 4.0f };
    settings.rate       = 260.0f;
    settings.lifetime   = { 1.1f, 1.5f };
    settings.speed      = { 520.0f, 660.0f };
    settings.size       = { 26.0f, 40.0f };
    settings.aspect     = 0.10f;   // a streak rather than a blob
    settings.direction  = half_pi; // downward, under ortho_2d
    settings.spread     = 0.05f;
    settings.gravity    = { 0.0f, 260.0f };
    settings.blend      = gfx::BlendMode::Alpha;

    settings.colour_over_life.add(0.00f, { 0.72f, 0.84f, 1.00f, 0.00f }, Easing::OutQuad);
    settings.colour_over_life.add(0.08f, { 0.72f, 0.84f, 1.00f, 0.85f });
    settings.colour_over_life.add(1.00f, { 0.62f, 0.76f, 0.98f, 0.70f });
    return settings;
}

}  // namespace d1::render2d
