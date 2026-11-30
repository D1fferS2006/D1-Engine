// d1/core/slot_map.h
//
// What it does: stores things and hands back a Handle instead of a pointer.
//
// Why it exists — the problem it solves is worth stating plainly. If an enemy
// holds a pointer to its target and the target is deleted, that pointer now
// points at freed memory. Worse, if something new is allocated in the same
// place, the pointer silently refers to the wrong object and the bug looks
// like nonsense.
//
// A Handle carries an index *and* a generation number. Every time a slot is
// freed, its generation is bumped. An old handle still has the old generation,
// so get() compares them, sees the mismatch, and returns nullptr. A stale
// reference becomes a clean "it's gone" instead of a silent disaster.
//
// How it connects: entities, components and loaded assets are all stored this
// way. Event (next door) uses it for subscriptions.

#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace d1 {

struct Handle {
    uint32_t index      = 0;
    uint32_t generation = 0;  // 0 is never issued, so a default Handle is invalid

    bool valid() const { return generation != 0; }
    friend bool operator==(Handle, Handle) = default;
};

template <typename T>
class SlotMap {
public:
    Handle insert(T value) {
        uint32_t index;
        if (!free_.empty()) {
            index = free_.back();
            free_.pop_back();
        } else {
            index = static_cast<uint32_t>(slots_.size());
            slots_.emplace_back();
        }

        Slot& slot = slots_[index];
        slot.value    = std::move(value);
        slot.occupied = true;
        if (slot.generation == 0) slot.generation = 1;
        ++count_;
        return Handle{ index, slot.generation };
    }

    bool remove(Handle handle) {
        Slot* slot = slot_for(handle);
        if (!slot) return false;

        slot->value    = T{};
        slot->occupied = false;
        // This single increment is what makes every existing handle to this
        // slot go stale. Generation 0 is reserved, so it is skipped on wrap.
        ++slot->generation;
        if (slot->generation == 0) slot->generation = 1;

        free_.push_back(handle.index);
        --count_;
        return true;
    }

    T*       get(Handle handle)       { Slot* s = slot_for(handle); return s ? &s->value : nullptr; }
    const T* get(Handle handle) const { const Slot* s = slot_for(handle); return s ? &s->value : nullptr; }

    bool   contains(Handle handle) const { return slot_for(handle) != nullptr; }
    size_t size() const                  { return count_; }
    bool   empty() const                 { return count_ == 0; }

    void clear() {
        slots_.clear();
        free_.clear();
        count_ = 0;
    }

    // Visits every live item as fn(Handle, T&).
    template <typename Fn>
    void for_each(Fn&& fn) {
        for (uint32_t i = 0; i < static_cast<uint32_t>(slots_.size()); ++i) {
            if (slots_[i].occupied) fn(Handle{ i, slots_[i].generation }, slots_[i].value);
        }
    }

    // The same, without being allowed to change anything. Added at step 19,
    // where a Registry wants to list what it is holding from a const method.
    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (uint32_t i = 0; i < static_cast<uint32_t>(slots_.size()); ++i) {
            if (slots_[i].occupied) fn(Handle{ i, slots_[i].generation }, slots_[i].value);
        }
    }

private:
    struct Slot {
        T        value{};
        uint32_t generation = 0;
        bool     occupied   = false;
    };

    Slot* slot_for(Handle handle) {
        return const_cast<Slot*>(static_cast<const SlotMap*>(this)->slot_for(handle));
    }

    const Slot* slot_for(Handle handle) const {
        if (!handle.valid() || handle.index >= slots_.size()) return nullptr;
        const Slot& slot = slots_[handle.index];
        if (!slot.occupied || slot.generation != handle.generation) return nullptr;
        return &slot;
    }

    std::vector<Slot>     slots_;
    std::vector<uint32_t> free_;
    size_t                count_ = 0;
};

}  // namespace d1
