// tests/world/scene_test.cpp
//
// These assertions are the residue of a proof, not a description of the code.
// Before any of this was written, the design was fuzzed against a std::map
// reference model — 200,000 random spawn / add / remove / destroy operations,
// comparing every result and the whole packed array against the obviously
// correct version. The properties below are the ones that run found worth
// keeping, plus the ones the fuzz could not reach.
//
// Three mutations proved the fuzz discriminates: dropping the generation check
// in get(), forgetting the swap fix-up in remove(), and not bumping the
// generation on destroy() were all caught. A fourth — letting a generation wrap
// to 0 — was **not** caught, because wrapping a 32-bit counter needs about four
// billion destroys of one slot. That is why next_generation() is a separate
// function: it is the only way that rule gets tested at all.
//
// No window, no GPU, no maths. Pure data.

#include "d1/world/scene.h"
#include "tests/test.h"

namespace {

struct Health { int value = 0; };
struct Name   { int id    = 0; };

}  // namespace

D1_TEST(a_default_entity_is_nobody) {
    const d1::EntityId nobody;
    CHECK(!nobody.valid());

    d1::Scene scene;
    CHECK(!scene.alive(nobody));
    CHECK(scene.get<Health>(nobody) == nullptr);
    CHECK(!scene.destroy(nobody));
}

D1_TEST(spawning_and_destroying_tracks_the_count) {
    d1::Scene scene;
    CHECK(scene.empty());

    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();
    CHECK_EQ(scene.size(), size_t(2));
    CHECK(scene.alive(a));
    CHECK(scene.alive(b));

    CHECK(scene.destroy(a));
    CHECK_EQ(scene.size(), size_t(1));
    CHECK(!scene.alive(a));
    CHECK(scene.alive(b));

    // Destroying twice is false, not a crash and not a double free.
    CHECK(!scene.destroy(a));
    CHECK_EQ(scene.size(), size_t(1));
}

D1_TEST(a_reused_slot_does_not_answer_for_the_entity_that_had_it) {
    // The single most important property here, and the reason entities are not
    // pointers. Destroy an entity, spawn another that reuses its index, and the
    // old handle must still report dead — not "alive", and not the new
    // entity's components.
    d1::Scene scene;

    const d1::EntityId first = scene.spawn();
    scene.add(first, Health{ 30 });
    CHECK(scene.destroy(first));

    const d1::EntityId second = scene.spawn();
    scene.add(second, Health{ 99 });

    CHECK_EQ(second.index, first.index);        // the slot really was reused
    CHECK_NE(second.generation, first.generation);

    CHECK(!scene.alive(first));
    CHECK(scene.get<Health>(first) == nullptr);
    REQUIRE(scene.get<Health>(second) != nullptr);
    CHECK_EQ(scene.get<Health>(second)->value, 99);
}

D1_TEST(a_recycled_slot_starts_with_no_components) {
    // Destroy must clear every store, or the next entity to land on that index
    // inherits a dead one's components.
    d1::Scene scene;
    const d1::EntityId first = scene.spawn();
    scene.add(first, Health{ 30 });
    scene.add(first, Name{ 7 });
    CHECK_EQ(scene.count<Health>(), size_t(1));

    scene.destroy(first);
    CHECK_EQ(scene.count<Health>(), size_t(0));
    CHECK_EQ(scene.count<Name>(), size_t(0));

    const d1::EntityId second = scene.spawn();
    CHECK(scene.get<Health>(second) == nullptr);
    CHECK(scene.get<Name>(second) == nullptr);
}

D1_TEST(adding_the_same_component_twice_overwrites) {
    d1::Scene scene;
    const d1::EntityId e = scene.spawn();

    scene.add(e, Health{ 30 });
    scene.add(e, Health{ 12 });
    REQUIRE(scene.get<Health>(e) != nullptr);
    CHECK_EQ(scene.get<Health>(e)->value, 12);
    CHECK_EQ(scene.count<Health>(), size_t(1));   // one component, not two
}

D1_TEST(adding_to_a_dead_entity_does_nothing) {
    d1::Scene scene;
    const d1::EntityId e = scene.spawn();
    scene.destroy(e);

    scene.add(e, Health{ 30 });
    CHECK(scene.get<Health>(e) == nullptr);
    CHECK_EQ(scene.count<Health>(), size_t(0));
}

D1_TEST(component_types_do_not_interfere) {
    d1::Scene scene;
    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();

    scene.add(a, Health{ 30 });
    scene.add(b, Name{ 4 });

    CHECK(scene.has<Health>(a));
    CHECK(!scene.has<Name>(a));
    CHECK(scene.has<Name>(b));
    CHECK(!scene.has<Health>(b));
    CHECK_EQ(scene.count<Health>(), size_t(1));
    CHECK_EQ(scene.count<Name>(), size_t(1));
}

D1_TEST(removing_a_component_leaves_the_entity_alive) {
    d1::Scene scene;
    const d1::EntityId e = scene.spawn();
    scene.add(e, Health{ 30 });

    CHECK(scene.remove<Health>(e));
    CHECK(scene.alive(e));                  // the entity, not the component
    CHECK(scene.get<Health>(e) == nullptr);
    CHECK(!scene.remove<Health>(e));        // already gone
}

D1_TEST(each_visits_every_component_exactly_once) {
    d1::Scene scene;
    int expected_total = 0;
    for (int i = 0; i < 50; ++i) {
        scene.add(scene.spawn(), Health{ i });
        expected_total += i;
    }

    int visited = 0;
    int total   = 0;
    scene.each<Health>([&](d1::EntityId, Health& h) {
        ++visited;
        total += h.value;
    });
    CHECK_EQ(visited, 50);
    CHECK_EQ(total, expected_total);
}

D1_TEST(each_can_destroy_the_entity_it_is_looking_at) {
    // remove() swaps the last element into the hole, so a forwards walk would
    // skip whatever got swapped in. for_each runs backwards precisely so that
    // this — the commonest thing a system does — is safe. The count is the
    // proof: 100 visits, not 50-something.
    d1::Scene scene;
    for (int i = 0; i < 100; ++i) scene.add(scene.spawn(), Health{ i });

    int visited = 0;
    scene.each<Health>([&](d1::EntityId e, Health& h) {
        ++visited;
        if (h.value % 2 == 0) scene.destroy(e);
    });

    CHECK_EQ(visited, 100);
    CHECK_EQ(scene.count<Health>(), size_t(50));
    CHECK_EQ(scene.size(), size_t(50));

    // and what survived is the odd half, not an arbitrary half
    scene.each<Health>([&](d1::EntityId, Health& h) { CHECK_EQ(h.value % 2, 1); });
}

D1_TEST(each_over_a_type_never_used_is_empty_not_a_crash) {
    d1::Scene scene;
    scene.spawn();

    int visited = 0;
    scene.each<Health>([&](d1::EntityId, Health&) { ++visited; });
    CHECK_EQ(visited, 0);
    CHECK_EQ(scene.count<Health>(), size_t(0));
    CHECK(!scene.has<Health>(scene.spawn()));
}

D1_TEST(clear_empties_everything) {
    d1::Scene scene;
    const d1::EntityId e = scene.spawn();
    scene.add(e, Health{ 30 });

    scene.clear();
    CHECK(scene.empty());
    CHECK_EQ(scene.size(), size_t(0));
    CHECK_EQ(scene.count<Health>(), size_t(0));
    CHECK(!scene.alive(e));
}

D1_TEST(a_generation_never_becomes_zero_when_it_wraps) {
    // The one rule fuzzing cannot reach: wrapping a 32-bit counter takes about
    // four billion destroys of one slot. Deleting the skip left a 200,000
    // operation random test completely green, which is why this is a named
    // function with a test of its own rather than a line inside destroy().
    //
    // Zero is what a default EntityId carries, so a slot that wrapped to 0
    // would make `EntityId{}` — "nobody" — suddenly match a real live entity.
    CHECK_EQ(d1::next_generation(1), 2u);
    CHECK_EQ(d1::next_generation(41), 42u);
    CHECK_EQ(d1::next_generation(0xFFFFFFFFu), 1u);
    CHECK_NE(d1::next_generation(0xFFFFFFFFu), 0u);
}

D1_TEST(removing_from_the_middle_keeps_the_moved_entity_findable) {
    // remove() fills the hole by moving the LAST element into it, which means
    // that element's own lookup entry has to be updated to follow it. Forget
    // that one line and everything still appears to work — until the moved
    // entity is asked about, and answers with somebody else's component or
    // reads off the end of the array.
    //
    // Written after mutation testing: deleting that line left the whole suite
    // green, because every other test here either removes the only component or
    // never looks one up again afterwards.
    d1::Scene scene;
    d1::EntityId ids[5];
    for (int i = 0; i < 5; ++i) {
        ids[i] = scene.spawn();
        scene.add(ids[i], Health{ i });
    }

    // Take one out of the middle; the last one moves into its place.
    CHECK(scene.remove<Health>(ids[1]));
    CHECK_EQ(scene.count<Health>(), size_t(4));

    // The moved entity must still be found, with its own value.
    REQUIRE(scene.get<Health>(ids[4]) != nullptr);
    CHECK_EQ(scene.get<Health>(ids[4])->value, 4);

    // and everyone else is undisturbed
    CHECK(scene.get<Health>(ids[1]) == nullptr);
    for (int i : { 0, 2, 3 }) {
        REQUIRE(scene.get<Health>(ids[i]) != nullptr);
        CHECK_EQ(scene.get<Health>(ids[i])->value, i);
    }
}

D1_TEST(the_store_refuses_a_stale_entity_on_its_own) {
    // Scene::get checks alive() before it ever reaches the store, so going
    // through Scene cannot prove the store protects itself. A system holding a
    // ComponentStore& does not get that check, and the store's header claims it
    // answers correctly anyway. This is that claim, tested directly — without
    // it, deleting the store's generation check left the suite green.
    d1::Scene scene;

    const d1::EntityId first = scene.spawn();
    scene.add(first, Health{ 30 });
    scene.destroy(first);

    const d1::EntityId second = scene.spawn();
    scene.add(second, Health{ 99 });
    REQUIRE_EQ(second.index, first.index);        // same slot, new generation

    d1::ComponentStore<Health>& store = scene.store<Health>();
    CHECK(store.get(first) == nullptr);           // not the new entity's 99
    CHECK(!store.contains(first));
    REQUIRE(store.get(second) != nullptr);
    CHECK_EQ(store.get(second)->value, 99);
}

D1_TEST(the_store_can_be_walked_as_packed_arrays) {
    // The other half of "one storage, two ways to use it": a system that wants
    // the arrays themselves rather than a callback.
    d1::Scene scene;
    for (int i = 0; i < 8; ++i) scene.add(scene.spawn(), Health{ i });

    d1::ComponentStore<Health>& store = scene.store<Health>();
    REQUIRE_EQ(store.size(), size_t(8));
    CHECK_EQ(store.entities().size(), size_t(8));
    CHECK_EQ(store.values().size(), size_t(8));

    // position i in one lines up with position i in the other
    int total = 0;
    for (size_t i = 0; i < store.size(); ++i) {
        CHECK(scene.alive(store.entities()[i]));
        total += store.values()[i].value;
    }
    CHECK_EQ(total, 0 + 1 + 2 + 3 + 4 + 5 + 6 + 7);
}
