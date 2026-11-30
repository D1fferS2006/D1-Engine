// d1/world/component_store.h
//
// What it does: holds every component of one type — every Sprite, or every
// Health — in one packed array, and remembers which entity each one belongs to.
//
// Why packed: the two things a game does with components pull in opposite
// directions. A system wants to walk *all* of them in order, as fast as memory
// can feed the CPU. A piece of gameplay wants to ask about *one* entity, right
// now. An array of components per entity is good at the first and hopeless at
// the second; a map from entity to component is the reverse.
//
// A **sparse set** does both, with three arrays:
//
//     values_    the components, packed with no gaps      -> systems walk this
//     dense_     which entity owns each one, same order   -> and this
//     sparse_    entity index -> position in the above    -> lookups use this
//
// Looking one up is two array reads. Walking them all is a straight line
// through memory. The cost is that removing swaps the last element into the
// hole, so **the order changes as things are removed** — see for_each below.
//
//     ComponentStore<Health> health;
//     health.add(goblin, Health{ 30 });
//     if (Health* h = health.get(goblin)) h->value -= 10;
//     health.remove(goblin);
//
// **A stale entity never finds a component**, even after its slot has been
// reused by a new entity that has one. That is what dense_ is really for: it
// stores the whole EntityId, generation included, so get() can compare and say
// no. The store answers correctly on its own, without having to ask anything
// else whether that entity is still alive.
//
// Normally used through Scene, which owns one of these per component type and
// clears all of them when an entity is destroyed.

#pragma once

#include "d1/world/entity.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace d1 {

// Identity for a component type, without RTTI (which the style rule bans).
//
// Each instantiation of this function template gets its own `marker`, so the
// address of that marker is a value unique to T and stable for the life of the
// program. Four lines, no machinery, and it is what lets Scene keep one store
// per type in a single list. `typeid` would do the same with RTTI switched on;
// this costs nothing and works with it off.
using ComponentTypeId = const void*;

template <typename T>
ComponentTypeId component_type_id() {
    static const char marker = 0;
    return &marker;
}

template <typename T>
class ComponentStore {
public:
    // Adds, or overwrites what is already there. Overwriting rather than
    // refusing is the friendlier rule: "this entity now has this component with
    // this value" is what the caller meant either way.
    //
    // It does **not** check that the entity is alive — it cannot, since it has
    // no registry to ask. Scene::add does that check before calling this.
    void add(EntityId entity, T value) {
        if (T* existing = get(entity)) {
            *existing = value;
            return;
        }
        if (entity.index >= sparse_.size()) sparse_.resize(entity.index + 1, none);
        sparse_[entity.index] = static_cast<uint32_t>(dense_.size());
        dense_.push_back(entity);
        values_.push_back(std::move(value));
    }

    // False if the entity did not have one. Removing swaps the last element
    // into the gap, so positions change; nothing outside may hold one.
    bool remove(EntityId entity) {
        if (get(entity) == nullptr) return false;

        const uint32_t hole = sparse_[entity.index];
        const uint32_t last = static_cast<uint32_t>(dense_.size()) - 1;
        if (hole != last) {
            dense_[hole]  = dense_[last];
            values_[hole] = std::move(values_[last]);
            // The moved element's own lookup has to follow it. Forgetting this
            // line is the classic sparse-set bug: everything keeps working
            // until the moved entity is asked about, and then it answers with
            // somebody else's component.
            sparse_[dense_[hole].index] = hole;
        }
        dense_.pop_back();
        values_.pop_back();
        sparse_[entity.index] = none;
        return true;
    }

    // nullptr if this entity has no component of this type, **or if the handle
    // is stale** — a destroyed entity whose index has been reused by a new one
    // reports nothing, rather than the new entity's component.
    T* get(EntityId entity) {
        if (!entity.valid() || entity.index >= sparse_.size()) return nullptr;
        const uint32_t dense_index = sparse_[entity.index];
        if (dense_index == none) return nullptr;
        if (!(dense_[dense_index] == entity)) return nullptr;   // generation differs
        return &values_[dense_index];
    }

    const T* get(EntityId entity) const {
        return const_cast<ComponentStore*>(this)->get(entity);
    }

    bool contains(EntityId entity) const { return get(entity) != nullptr; }

    size_t size() const { return values_.size(); }
    bool   empty() const { return values_.empty(); }

    void clear() {
        values_.clear();
        dense_.clear();
        sparse_.clear();
    }

    // Walks every component, in memory order, calling fn(EntityId, T&).
    //
    // **Backwards on purpose.** remove() swaps the last element into the hole,
    // so a forwards walk that removes the current element would skip whatever
    // was swapped in. Going backwards, the swapped-in element always lands at a
    // position already visited, which makes "remove the thing I am looking at"
    // safe — the single most common thing a system wants to do. Adding during
    // a walk is still not safe, and there is no cheap way to make it so; queue
    // those and add them afterwards.
    template <typename Fn>
    void for_each(Fn&& fn) {
        for (size_t i = values_.size(); i-- > 0;) fn(dense_[i], values_[i]);
    }

    // The packed arrays, for a system that wants them directly. Same order as
    // each other; position i in one matches position i in the other.
    std::span<const EntityId> entities() const { return dense_; }
    std::span<T>              values() { return values_; }

private:
    static constexpr uint32_t none = 0xFFFFFFFFu;

    std::vector<T>        values_;
    std::vector<EntityId> dense_;
    std::vector<uint32_t> sparse_;
};

}  // namespace d1
