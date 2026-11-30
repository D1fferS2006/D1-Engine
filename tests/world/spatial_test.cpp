// tests/world/spatial_test.cpp
//
// The only claim that really matters is that a query returns exactly what
// checking every entity would return — no more, and crucially no fewer. A
// spatial index that quietly loses things produces bugs that look like
// rendering or physics faults, miles from the cause.
//
// So the centre of this file is a fuzz against brute force. The rest pins down
// the things the benchmark and the design notes claim.

#include "d1/world/spatial.h"
#include "tests/test.h"

#include <algorithm>
#include <vector>

namespace {

d1::AABB box_around(d1::Vec3 centre, float half) {
    return d1::AABB{ centre - d1::Vec3{ half, half, half }, centre + d1::Vec3{ half, half, half } };
}

// A tiny deterministic generator, so a failure is the same failure next run.
struct Rng {
    uint32_t state = 12345;
    uint32_t next() {
        state = state * 1664525u + 1013904223u;
        return state;
    }
    float range(float lo, float hi) {
        return lo + (hi - lo) * (static_cast<float>(next() % 100000u) / 100000.0f);
    }
};

std::vector<d1::EntityId> sorted(std::vector<d1::EntityId> ids) {
    std::sort(ids.begin(), ids.end(), [](d1::EntityId a, d1::EntityId b) {
        return a.index < b.index;
    });
    return ids;
}

}  // namespace

D1_TEST(a_query_returns_what_brute_force_returns) {
    // The one that matters. 400 entities with real extents, then 300 random
    // box queries compared against checking every entity by hand.
    d1::SpatialGrid grid(10.0f);
    Rng             rng;

    struct Item {
        d1::EntityId id;
        d1::AABB     bounds;
    };
    std::vector<Item> items;

    for (uint32_t i = 1; i <= 400; ++i) {
        const d1::EntityId id{ i, 1 };
        const d1::Vec3     centre{ rng.range(-120.0f, 120.0f), rng.range(-40.0f, 40.0f),
                               rng.range(-120.0f, 120.0f) };
        const d1::AABB     bounds = box_around(centre, rng.range(0.5f, 6.0f));
        grid.insert(id, bounds);
        items.push_back({ id, bounds });
    }
    REQUIRE_EQ(grid.size(), size_t(400));

    std::vector<d1::EntityId> found;
    int mismatches = 0;
    for (int q = 0; q < 300; ++q) {
        const d1::AABB query = box_around({ rng.range(-120.0f, 120.0f), rng.range(-40.0f, 40.0f),
                                            rng.range(-120.0f, 120.0f) },
                                          rng.range(2.0f, 30.0f));
        grid.query(query, found);

        std::vector<d1::EntityId> expected;
        for (const Item& item : items) {
            if (d1::overlaps(item.bounds, query)) expected.push_back(item.id);
        }
        if (sorted(found) != sorted(expected)) ++mismatches;
    }
    CHECK_EQ(mismatches, 0);
}

D1_TEST(a_sphere_query_is_a_sphere_and_not_its_box) {
    // The corner of a query box is further away than its face. An entity
    // sitting diagonally beyond the radius must not come back, or "within 10
    // metres" quietly means "within 17 metres" along the diagonals.
    d1::SpatialGrid grid(4.0f);

    const d1::EntityId on_axis{ 1, 1 };
    const d1::EntityId on_diagonal{ 2, 1 };
    grid.insert(on_axis, d1::Vec3{ 9.0f, 0.0f, 0.0f });    // inside a radius of 10
    grid.insert(on_diagonal, d1::Vec3{ 7.0f, 7.0f, 0.0f }); // 9.9 away... just inside
    const d1::EntityId far_diagonal{ 3, 1 };
    grid.insert(far_diagonal, d1::Vec3{ 8.0f, 8.0f, 0.0f }); // 11.3 away: outside

    std::vector<d1::EntityId> found;
    grid.query(d1::Sphere{ { 0.0f, 0.0f, 0.0f }, 10.0f }, found);

    CHECK_EQ(found.size(), size_t(2));
    CHECK(std::find(found.begin(), found.end(), on_axis) != found.end());
    CHECK(std::find(found.begin(), found.end(), on_diagonal) != found.end());
    CHECK(std::find(found.begin(), found.end(), far_diagonal) == found.end());
}

D1_TEST(something_spanning_many_cells_is_returned_once) {
    // A big entity is filed under every cell it touches. Without the
    // de-duplication it would come back once per shared cell, and a caller
    // counting hits or applying damage would do it several times.
    d1::SpatialGrid grid(2.0f);

    const d1::EntityId big{ 7, 1 };
    grid.insert(big, box_around({ 0.0f, 0.0f, 0.0f }, 9.0f));   // spans ~9 cells per axis

    std::vector<d1::EntityId> found;
    grid.query(box_around({ 0.0f, 0.0f, 0.0f }, 8.0f), found);
    CHECK_EQ(found.size(), size_t(1));

    grid.query(d1::Sphere{ { 0.0f, 0.0f, 0.0f }, 8.0f }, found);
    CHECK_EQ(found.size(), size_t(1));
}

D1_TEST(removing_takes_it_out_of_every_cell_it_was_in) {
    d1::SpatialGrid grid(2.0f);
    const d1::EntityId big{ 7, 1 };
    grid.insert(big, box_around({ 0.0f, 0.0f, 0.0f }, 9.0f));
    CHECK_GT(grid.occupied_cells(), size_t(100));

    CHECK(grid.remove(big));
    CHECK_EQ(grid.size(), size_t(0));

    // Empty cells are dropped rather than left behind, or a world that has been
    // walked through once keeps the cost of everywhere it has ever been.
    CHECK_EQ(grid.occupied_cells(), size_t(0));

    std::vector<d1::EntityId> found;
    grid.query(box_around({ 0.0f, 0.0f, 0.0f }, 20.0f), found);
    CHECK(found.empty());
    CHECK(!grid.remove(big));       // already gone
}

D1_TEST(inserting_again_moves_it_rather_than_duplicating_it) {
    d1::SpatialGrid grid(5.0f);
    const d1::EntityId id{ 3, 1 };

    grid.insert(id, d1::Vec3{ 0.0f, 0.0f, 0.0f });
    grid.insert(id, d1::Vec3{ 100.0f, 0.0f, 0.0f });
    CHECK_EQ(grid.size(), size_t(1));

    std::vector<d1::EntityId> found;
    grid.query(box_around({ 0.0f, 0.0f, 0.0f }, 5.0f), found);
    CHECK(found.empty());                       // not where it used to be

    grid.query(box_around({ 100.0f, 0.0f, 0.0f }, 5.0f), found);
    CHECK_EQ(found.size(), size_t(1));          // and exactly once where it is
}

D1_TEST(negative_coordinates_work_because_there_is_no_origin) {
    // A dense array needs a world minimum to subtract; a hash does not. Entities
    // well into negative space must behave exactly like positive ones, and the
    // cell boundary at zero must not be special.
    d1::SpatialGrid grid(4.0f);
    const d1::EntityId left{ 1, 1 };
    const d1::EntityId right{ 2, 1 };
    grid.insert(left, d1::Vec3{ -1000.5f, -2000.5f, -3000.5f });
    grid.insert(right, d1::Vec3{ 1000.5f, 2000.5f, 3000.5f });

    std::vector<d1::EntityId> found;
    grid.query(box_around({ -1000.5f, -2000.5f, -3000.5f }, 1.0f), found);
    REQUIRE_EQ(found.size(), size_t(1));
    CHECK(found[0] == left);

    // Straddling zero, where floor() of a negative number is the easy mistake.
    const d1::EntityId just_below{ 3, 1 };
    const d1::EntityId just_above{ 4, 1 };
    grid.insert(just_below, d1::Vec3{ -0.5f, 0.0f, 0.0f });
    grid.insert(just_above, d1::Vec3{ 0.5f, 0.0f, 0.0f });
    grid.query(box_around({ 0.0f, 0.0f, 0.0f }, 1.0f), found);
    CHECK_EQ(found.size(), size_t(2));
}

D1_TEST(changing_the_cell_size_keeps_every_entity) {
    d1::SpatialGrid grid(50.0f);
    for (uint32_t i = 1; i <= 50; ++i) {
        grid.insert(d1::EntityId{ i, 1 },
                    d1::Vec3{ static_cast<float>(i) * 3.0f, 0.0f, 0.0f });
    }
    REQUIRE_EQ(grid.size(), size_t(50));

    std::vector<d1::EntityId> before;
    grid.query(box_around({ 75.0f, 0.0f, 0.0f }, 200.0f), before);

    grid.set_cell_size(3.0f);
    CHECK_NEAR(grid.cell_size(), 3.0f, 1e-6f);
    CHECK_EQ(grid.size(), size_t(50));

    std::vector<d1::EntityId> after;
    grid.query(box_around({ 75.0f, 0.0f, 0.0f }, 200.0f), after);
    CHECK(sorted(before) == sorted(after));
}

D1_TEST(a_frustum_query_drops_what_is_behind_the_camera) {
    d1::SpatialGrid grid(8.0f);

    const d1::EntityId ahead{ 1, 1 };
    const d1::EntityId behind{ 2, 1 };
    const d1::EntityId far_left{ 3, 1 };
    grid.insert(ahead, box_around({ 0.0f, 0.0f, -30.0f }, 1.0f));
    grid.insert(behind, box_around({ 0.0f, 0.0f, 30.0f }, 1.0f));
    grid.insert(far_left, box_around({ -200.0f, 0.0f, -30.0f }, 1.0f));

    // Looking down -Z, which is the convention the camera uses.
    const d1::Mat4 projection = d1::perspective(d1::radians(60.0f), 1.0f, 0.1f);
    const d1::Mat4 view       = d1::look_at({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f });
    const d1::Frustum frustum = d1::frustum_from_matrix(projection * view);

    std::vector<d1::EntityId> found;
    grid.query(frustum, box_around({ 0.0f, 0.0f, 0.0f }, 400.0f), found);

    CHECK(std::find(found.begin(), found.end(), ahead) != found.end());
    CHECK(std::find(found.begin(), found.end(), behind) == found.end());
    CHECK(std::find(found.begin(), found.end(), far_left) == found.end());
}

D1_TEST(cells_spanned_says_what_a_query_will_cost) {
    // The number the design notes are about: a query visits this many cells
    // whether or not anything is in them.
    d1::SpatialGrid grid(10.0f);

    // A 5-unit box can still straddle a boundary, so this is 1 or 8, not
    // exactly 1 — which is itself worth knowing.
    CHECK_LE(grid.cells_spanned(box_around({ 0.0f, 0.0f, 0.0f }, 2.5f)), size_t(8));

    // 500 units across at cell 10 is 51 cells per axis. That is the case
    // measured at 85x SLOWER than checking everything.
    CHECK_GT(grid.cells_spanned(box_around({ 0.0f, 0.0f, 0.0f }, 250.0f)), size_t(100000));
}

D1_TEST(cells_are_the_same_size_on_both_sides_of_zero) {
    // std::floor, not a cast. A cast truncates towards zero, so -0.9 and +0.9
    // would both land in cell 0 and that one cell would be twice as wide as
    // every other -- twice the entities to check, right where a game's origin
    // usually is.
    //
    // Written after mutation testing: swapping floor for a cast left every
    // other test green, because insert() and query() both use this function and
    // a consistent mistake still finds everything. Nothing was WRONG, only
    // lumpy. This is the test that says which one was meant.
    const d1::SpatialGrid grid(4.0f);

    CHECK_EQ(grid.cell_of({ -0.5f, 0.0f, 0.0f }).x, -1);
    CHECK_EQ(grid.cell_of({ 0.5f, 0.0f, 0.0f }).x, 0);
    CHECK_EQ(grid.cell_of({ -4.5f, 0.0f, 0.0f }).x, -2);
    CHECK_EQ(grid.cell_of({ -8.0f, 0.0f, 0.0f }).x, -2);

    // Every cell is exactly one cell wide, including the ones below zero.
    const d1::AABB below = grid.bounds_of_cell(grid.cell_of({ -0.5f, 0.0f, 0.0f }));
    const d1::AABB above = grid.bounds_of_cell(grid.cell_of({ 0.5f, 0.0f, 0.0f }));
    CHECK_NEAR(below.max.x - below.min.x, 4.0f, 1e-6f);
    CHECK_NEAR(above.max.x - above.min.x, 4.0f, 1e-6f);
    CHECK_NEAR(below.max.x, above.min.x, 1e-6f);   // and they meet, with no gap
}

D1_TEST(moving_something_releases_the_cells_it_left) {
    // A query would not notice this: the stale cell still lists the entity, but
    // the exact bounds test rejects it, so the ANSWER stays right while the
    // cells quietly accumulate. Only the cell count shows it, which is why this
    // test looks at that rather than at query results.
    //
    // Mutation testing found the gap: deleting the remove() inside insert()
    // left every other test in this file green.
    d1::SpatialGrid grid(5.0f);
    const d1::EntityId id{ 3, 1 };

    grid.insert(id, d1::Vec3{ 0.0f, 0.0f, 0.0f });
    const size_t after_first = grid.occupied_cells();
    REQUIRE_EQ(after_first, size_t(1));

    for (int step = 1; step <= 20; ++step) {
        grid.insert(id, d1::Vec3{ static_cast<float>(step) * 50.0f, 0.0f, 0.0f });
    }

    CHECK_EQ(grid.size(), size_t(1));
    CHECK_EQ(grid.occupied_cells(), size_t(1));   // one entity, one cell, still
}

D1_TEST(a_frustum_query_rejects_things_in_a_cell_that_only_partly_overlaps) {
    // A cell is a cube; the frustum is a cone. A cell near the camera can be
    // half in and half out, and everything in the outside half must still be
    // rejected -- by testing the entity, not just its cell.
    //
    // Mutation testing found this one too: removing the per-entity test left
    // the earlier frustum test green, because its entities happened to sit in
    // cells that missed the frustum entirely.
    d1::SpatialGrid grid(50.0f);

    const d1::EntityId near_axis{ 1, 1 };
    const d1::EntityId same_cell_far_out{ 2, 1 };
    // Fully inside the cell x[0,50] y[0,50] z[-50,0] -- a box centred on the
    // axis would straddle zero and land in four cells instead of one.
    grid.insert(near_axis, box_around({ 2.0f, 2.0f, -5.0f }, 0.5f));

    // Same cell as the one above (x 0..50, y 0..50, z -50..0), but far outside
    // the cone, which is only about 3 units wide at that depth.
    grid.insert(same_cell_far_out, box_around({ 45.0f, 45.0f, -5.0f }, 0.5f));
    REQUIRE_EQ(grid.occupied_cells(), size_t(1));   // they really are in one cell

    const d1::Mat4 projection = d1::perspective(d1::radians(60.0f), 1.0f, 0.1f);
    const d1::Mat4 view       = d1::look_at({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f });
    const d1::Frustum frustum = d1::frustum_from_matrix(projection * view);

    std::vector<d1::EntityId> found;
    grid.query(frustum, box_around({ 0.0f, 0.0f, 0.0f }, 200.0f), found);

    CHECK(std::find(found.begin(), found.end(), near_axis) != found.end());
    CHECK(std::find(found.begin(), found.end(), same_cell_far_out) == found.end());
}

D1_TEST(an_invalid_entity_is_refused_rather_than_filed) {
    d1::SpatialGrid grid(10.0f);
    grid.insert(d1::EntityId{}, d1::Vec3{ 0.0f, 0.0f, 0.0f });
    CHECK_EQ(grid.size(), size_t(0));
    CHECK(!grid.contains(d1::EntityId{}));
}

D1_TEST(clear_empties_the_cells_as_well_as_the_entities) {
    d1::SpatialGrid grid(10.0f);
    for (uint32_t i = 1; i <= 20; ++i) {
        grid.insert(d1::EntityId{ i, 1 }, d1::Vec3{ static_cast<float>(i) * 25.0f, 0.0f, 0.0f });
    }
    CHECK_GT(grid.occupied_cells(), size_t(0));

    grid.clear();
    CHECK(grid.empty());
    CHECK_EQ(grid.occupied_cells(), size_t(0));
}

D1_TEST(bounds_of_reports_what_it_was_filed_with) {
    d1::SpatialGrid grid(10.0f);
    const d1::EntityId id{ 5, 2 };
    const d1::AABB     bounds = box_around({ 1.0f, 2.0f, 3.0f }, 4.0f);
    grid.insert(id, bounds);

    const d1::AABB* stored = grid.bounds_of(id);
    REQUIRE(stored != nullptr);
    CHECK_NEAR(stored->min.x, bounds.min.x, 1e-6f);
    CHECK_NEAR(stored->max.z, bounds.max.z, 1e-6f);

    // A different generation in the same slot is a different entity.
    CHECK(grid.bounds_of(d1::EntityId{ 5, 3 }) == nullptr);
    CHECK(!grid.contains(d1::EntityId{ 5, 3 }));
}
