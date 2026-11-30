// d1/world/scene.h
//
// What it does: holds the things in a world and what each of them is made of.
// Spawn an entity, give it components, ask what it has, destroy it. This is the
// ECS, and it is a few hundred lines.
//
// The idea in one paragraph: a game object is not a class. It is an id, plus
// whatever components happen to be attached to that id. A crate is an id with a
// Transform and a Sprite; give the same id a Health and it can be damaged; give
// it a Velocity and it moves. Nothing was subclassed, nothing was rewritten, and
// the code that moves things does not know or care what else those things are.
// That is the whole reason engines are built this way, and it is why there is no
// GameObject base class here to inherit from.
//
//     Scene scene;
//
//     EntityId crate = scene.spawn();
//     scene.add(crate, Transform{ .position = { 3, 0, 0 } });
//     scene.add(crate, Sprite{ .texture = wood });
//
//     // a system: walk one component type tightly, ask about the rest
//     scene.each<Velocity>([&](EntityId e, Velocity& v) {
//         if (Transform* t = scene.get<Transform>(e)) t->position += v.value * dt;
//     });
//
//     scene.destroy(crate);          // every component goes with it
//
// **Components are your types, not ours.** Any copyable struct works, and the
// engine has never heard of it. The store for a type is created the first time
// that type is used, which is what lets a game invent components without editing
// the engine.
//
// **Two components at once is a walk plus a lookup**, as above — deliberately.
// A `view<Transform, Sprite>()` that yields both at once reads better and costs a
// variadic template, a custom iterator and about 150 lines nobody would want to
// read, which is exactly what the code style in README.md bans. The lookup is two
// array reads. If a profile ever says that is the bottleneck, walk whichever
// store is smaller.
//
// **Destroying is safe and permanent.** Every handle to a destroyed entity
// reports dead, for good, even after its slot is reused — see entity.h.

#pragma once

#include "d1/world/component_store.h"
#include "d1/world/entity.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace d1 {

class Scene {
public:
    Scene() = default;
    ~Scene() { clear(); }

    Scene(const Scene&)            = delete;
    Scene& operator=(const Scene&) = delete;

    // ---- entities ----

    EntityId spawn() {
        uint32_t index;
        if (!free_.empty()) {
            index = free_.back();
            free_.pop_back();
        } else {
            index = static_cast<uint32_t>(generations_.size());
            generations_.push_back(0);
        }
        if (generations_[index] == 0) generations_[index] = 1;
        ++live_count_;
        return EntityId{ index, generations_[index] };
    }

    // False if it was already destroyed. Removes every component it had, from
    // every store, so nothing is left behind for a future entity to inherit
    // when the slot is reused.
    bool destroy(EntityId entity) {
        if (!alive(entity)) return false;

        for (StoreEntry& entry : stores_) entry.remove(entry.store.get(), entity);

        generations_[entity.index] = next_generation(generations_[entity.index]);
        free_.push_back(entity.index);
        --live_count_;
        return true;
    }

    bool alive(EntityId entity) const {
        return entity.valid() && entity.index < generations_.size() &&
               generations_[entity.index] == entity.generation;
    }

    size_t size() const { return live_count_; }
    bool   empty() const { return live_count_ == 0; }

    // Forgets everything: entities, components and the stores themselves.
    void clear() {
        stores_.clear();
        generations_.clear();
        free_.clear();
        live_count_ = 0;
    }

    // ---- components ----

    // Adds a component, or overwrites the one already there. Does nothing for a
    // dead or stale entity — quietly, because the alternative is either an
    // assert that fires on the ordinary "it died this frame" case, or a return
    // value nobody checks.
    template <typename T>
    void add(EntityId entity, T value) {
        if (!alive(entity)) return;
        store<T>().add(entity, std::move(value));
    }

    // nullptr when this entity has no such component, when it is dead, or when
    // the handle is stale. One check covers all three at the call site.
    template <typename T>
    T* get(EntityId entity) {
        if (!alive(entity)) return nullptr;
        ComponentStore<T>* found = find_store<T>();
        return found != nullptr ? found->get(entity) : nullptr;
    }

    template <typename T>
    bool has(EntityId entity) {
        return get<T>(entity) != nullptr;
    }

    template <typename T>
    bool remove(EntityId entity) {
        if (!alive(entity)) return false;
        ComponentStore<T>* found = find_store<T>();
        return found != nullptr && found->remove(entity);
    }

    // Calls fn(EntityId, T&) for every entity that has a T. Removing the
    // current entity's component, or destroying the current entity, is safe:
    // the walk runs backwards for exactly that reason — see
    // ComponentStore::for_each.
    template <typename T, typename Fn>
    void each(Fn&& fn) {
        if (ComponentStore<T>* found = find_store<T>()) found->for_each(fn);
    }

    template <typename T>
    size_t count() {
        ComponentStore<T>* found = find_store<T>();
        return found != nullptr ? found->size() : 0;
    }

    // The store itself, created on first use. For a system that wants the
    // packed arrays directly rather than a callback.
    template <typename T>
    ComponentStore<T>& store() {
        if (ComponentStore<T>* found = find_store<T>()) return *found;

        auto owned = std::make_unique<ComponentStore<T>>();
        ComponentStore<T>* raw = owned.get();
        stores_.push_back(StoreEntry{
            component_type_id<T>(),
            std::unique_ptr<void, void (*)(void*)>(owned.release(), &destroy_store<T>),
            &remove_from_store<T>,
        });
        return *raw;
    }

private:
    // Type erasure without inheritance: a void* plus the two functions that
    // know what it really is. Same shape as Console's command handlers, and for
    // the same reason — a virtual base class here would buy nothing but a
    // vtable and a rule about who may inherit from what.
    struct StoreEntry {
        ComponentTypeId                      type;
        std::unique_ptr<void, void (*)(void*)> store;
        void (*remove)(void*, EntityId);
    };

    template <typename T>
    static void destroy_store(void* store) {
        delete static_cast<ComponentStore<T>*>(store);
    }

    template <typename T>
    static void remove_from_store(void* store, EntityId entity) {
        static_cast<ComponentStore<T>*>(store)->remove(entity);
    }

    template <typename T>
    ComponentStore<T>* find_store() {
        const ComponentTypeId wanted = component_type_id<T>();
        for (StoreEntry& entry : stores_) {
            if (entry.type == wanted) return static_cast<ComponentStore<T>*>(entry.store.get());
        }
        return nullptr;
    }

    std::vector<StoreEntry> stores_;
    std::vector<uint32_t>   generations_;
    std::vector<uint32_t>   free_;
    size_t                  live_count_ = 0;
};

}  // namespace d1
