// d1/world/entity.h
//
// What it does: names a thing in the world with two integers, and lets you ask
// later whether that thing still exists.
//
// Why not a pointer: a game deletes things while other things are still holding
// references to them — the enemy that died while a missile was chasing it, the
// item picked up while the UI was showing its tooltip. A pointer to a deleted
// object is a crash, or worse, a pointer to whatever was allocated in its place,
// which reads as valid data and is somebody else's. An EntityId cannot do that.
// The generation makes a stale one *detectable*: ask, and you are told no.
//
//     EntityId goblin = scene.spawn();
//     scene.destroy(goblin);
//     scene.alive(goblin);            // false, now and forever
//     scene.get<Health>(goblin);      // nullptr, even after the slot is reused
//
// This is the same trick core/SlotMap already uses for assets, and deliberately
// the same shape — but a separate type, so the compiler stops you handing an
// asset handle to something expecting an entity. They are two integers either
// way; only the type keeps them apart.
//
// **Generation 0 is never issued**, so a default-constructed EntityId is always
// invalid and `EntityId{}` is a safe "nobody". When a generation would wrap past
// 0 it skips to 1, so it never becomes accidentally-valid.

#pragma once

#include <cstdint>

namespace d1 {

struct EntityId {
    uint32_t index      = 0;
    uint32_t generation = 0;   // 0 is never issued, so a default one is invalid

    bool valid() const { return generation != 0; }
    friend bool operator==(EntityId, EntityId) = default;
};

// The next generation for a slot being reused, skipping 0 so a recycled slot can
// never collide with a default-constructed EntityId.
//
// It is a named function for one reason: it is the only rule here that cannot be
// reached by testing the real thing. Wrapping a 32-bit counter takes about four
// billion destroys of the same slot, so a fuzz run over hundreds of thousands of
// operations never gets near it — proven, not assumed: deleting the skip left a
// 200,000-operation random test completely green. Pulled out like this, the one
// case that matters is a one-line test.
inline uint32_t next_generation(uint32_t current) {
    const uint32_t next = current + 1;
    return next == 0 ? 1 : next;
}

}  // namespace d1
