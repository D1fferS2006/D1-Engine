// tests/core/slot_map_test.cpp
//
// The point of SlotMap is that a handle to a deleted thing fails cleanly
// instead of silently pointing at whatever got put there next. Most of these
// tests are about that one promise.

#include "d1/core/slot_map.h"
#include "tests/test.h"

#include <string>

using d1::Handle;
using d1::SlotMap;

D1_TEST(slot_map_starts_empty) {
    SlotMap<int> map;
    CHECK(map.empty());
    CHECK_EQ(map.size(), 0u);
}

D1_TEST(slot_map_insert_then_get) {
    SlotMap<int> map;
    const Handle h = map.insert(42);

    CHECK(h.valid());
    CHECK_EQ(map.size(), 1u);
    CHECK(map.contains(h));
    REQUIRE(map.get(h) != nullptr);
    CHECK_EQ(*map.get(h), 42);
}

D1_TEST(slot_map_default_handle_is_invalid) {
    SlotMap<int> map;
    map.insert(1);

    // Generation 0 is never issued, which is what makes a zero-initialised
    // Handle safe to hold onto: it can never accidentally name a live slot.
    const Handle nothing;
    CHECK(!nothing.valid());
    CHECK(!map.contains(nothing));
    CHECK(map.get(nothing) == nullptr);
}

D1_TEST(slot_map_removed_handle_goes_stale) {
    SlotMap<int> map;
    const Handle h = map.insert(7);

    CHECK(map.remove(h));
    CHECK_EQ(map.size(), 0u);
    CHECK(!map.contains(h));
    CHECK(map.get(h) == nullptr);

    // Removing the same handle twice is a no-op, not a double free.
    CHECK(!map.remove(h));
}

D1_TEST(slot_map_reused_slot_rejects_the_old_handle) {
    // This is the whole reason the type exists. The second insert lands in the
    // slot the first one freed, and the first handle must not see it.
    SlotMap<int> map;
    const Handle first = map.insert(1);
    map.remove(first);
    const Handle second = map.insert(2);

    CHECK_EQ(first.index, second.index);           // same slot
    CHECK_NE(first.generation, second.generation); // different generation
    CHECK(map.get(first) == nullptr);
    REQUIRE(map.get(second) != nullptr);
    CHECK_EQ(*map.get(second), 2);
}

D1_TEST(slot_map_handles_stay_valid_when_others_are_removed) {
    SlotMap<int> map;
    const Handle a = map.insert(10);
    const Handle b = map.insert(20);
    const Handle c = map.insert(30);

    map.remove(b);

    CHECK_EQ(map.size(), 2u);
    REQUIRE(map.get(a) != nullptr);
    REQUIRE(map.get(c) != nullptr);
    CHECK_EQ(*map.get(a), 10);
    CHECK_EQ(*map.get(c), 30);
    CHECK(map.get(b) == nullptr);
}

D1_TEST(slot_map_for_each_visits_only_live_items) {
    SlotMap<int> map;
    map.insert(1);
    const Handle b = map.insert(2);
    map.insert(3);
    map.remove(b);

    int sum = 0;
    int visited = 0;
    map.for_each([&](Handle handle, int& value) {
        sum += value;
        ++visited;
        CHECK(map.contains(handle));  // the handle it hands back must work
    });

    CHECK_EQ(visited, 2);
    CHECK_EQ(sum, 4);
}

D1_TEST(slot_map_clear_invalidates_everything) {
    SlotMap<int> map;
    const Handle h = map.insert(5);
    map.clear();

    CHECK(map.empty());
    CHECK_EQ(map.size(), 0u);
    CHECK(map.get(h) == nullptr);
}

D1_TEST(slot_map_holds_non_trivial_values) {
    // Values get moved into slots and default-constructed out of them on
    // remove, so a type that owns memory has to survive the round trip.
    SlotMap<std::string> map;
    const Handle h = map.insert(std::string("a string long enough to heap allocate"));
    REQUIRE(map.get(h) != nullptr);
    CHECK_EQ(*map.get(h), "a string long enough to heap allocate");
    CHECK(map.remove(h));
}
