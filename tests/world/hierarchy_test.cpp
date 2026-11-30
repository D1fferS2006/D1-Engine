// tests/world/hierarchy_test.cpp
//
// The claim a hierarchy rests on is that a child's world transform is its
// parent's world transform combined with its own local one. Before any of this
// was written, that composition was measured against matrix multiplication —
// which is exact — over 20,000 random pairs, and it does NOT always agree. The
// findings are pinned down below so the design cannot quietly drift back.
//
// No window, no GPU. Pure data and maths.

#include "d1/world/hierarchy.h"
#include "tests/test.h"

#include <cmath>

namespace {

void check_matrices_match(const d1::Mat4& a, const d1::Mat4& b, float tolerance,
                          const char* what) {
    (void)what;
    for (size_t c = 0; c < 4; ++c) {
        CHECK_NEAR(a[c].x, b[c].x, tolerance);
        CHECK_NEAR(a[c].y, b[c].y, tolerance);
        CHECK_NEAR(a[c].z, b[c].z, tolerance);
        CHECK_NEAR(a[c].w, b[c].w, tolerance);
    }
}

}  // namespace

D1_TEST(a_root_ends_up_where_its_local_transform_says) {
    d1::Scene scene;
    const d1::EntityId root = scene.spawn();
    scene.add(root, d1::LocalTransform{ { .position = { 3.0f, 4.0f, 5.0f } } });

    d1::update_hierarchy(scene);

    const d1::Vec3 where = d1::world_position(scene, root);
    CHECK_NEAR(where.x, 3.0f, 1e-5f);
    CHECK_NEAR(where.y, 4.0f, 1e-5f);
    CHECK_NEAR(where.z, 5.0f, 1e-5f);
}

D1_TEST(a_child_is_placed_relative_to_its_parent) {
    d1::Scene scene;
    const d1::EntityId ship   = scene.spawn();
    const d1::EntityId turret = scene.spawn();

    scene.add(ship, d1::LocalTransform{ { .position = { 10.0f, 0.0f, 0.0f } } });
    scene.add(turret, d1::LocalTransform{ { .position = { 0.0f, 2.0f, 0.0f } } });
    REQUIRE(d1::set_parent(scene, turret, ship));

    d1::update_hierarchy(scene);

    const d1::Vec3 where = d1::world_position(scene, turret);
    CHECK_NEAR(where.x, 10.0f, 1e-5f);
    CHECK_NEAR(where.y, 2.0f, 1e-5f);
    CHECK_NEAR(where.z, 0.0f, 1e-5f);
}

D1_TEST(moving_the_parent_moves_the_child) {
    d1::Scene scene;
    const d1::EntityId ship   = scene.spawn();
    const d1::EntityId turret = scene.spawn();
    scene.add(ship, d1::LocalTransform{});
    scene.add(turret, d1::LocalTransform{ { .position = { 0.0f, 2.0f, 0.0f } } });
    REQUIRE(d1::set_parent(scene, turret, ship));

    d1::update_hierarchy(scene);
    CHECK_NEAR(d1::world_position(scene, turret).x, 0.0f, 1e-5f);

    scene.get<d1::LocalTransform>(ship)->value.position = { 100.0f, 0.0f, 0.0f };
    d1::update_hierarchy(scene);

    const d1::Vec3 where = d1::world_position(scene, turret);
    CHECK_NEAR(where.x, 100.0f, 1e-5f);
    CHECK_NEAR(where.y, 2.0f, 1e-5f);
}

D1_TEST(a_parent_rotation_swings_the_child_around) {
    // A quarter turn about Y takes a child two metres in front to two metres to
    // one side. Worked out by hand rather than from the code: +Z rotated 90
    // degrees about +Y lands on +X in a right-handed system.
    d1::Scene scene;
    const d1::EntityId hub  = scene.spawn();
    const d1::EntityId arm  = scene.spawn();
    scene.add(hub, d1::LocalTransform{ { .rotation = d1::quat_from_axis_y(d1::radians(90.0f)) } });
    scene.add(arm, d1::LocalTransform{ { .position = { 0.0f, 0.0f, 2.0f } } });
    REQUIRE(d1::set_parent(scene, arm, hub));

    d1::update_hierarchy(scene);

    const d1::Vec3 where = d1::world_position(scene, arm);
    CHECK_NEAR(where.x, 2.0f, 1e-4f);
    CHECK_NEAR(where.y, 0.0f, 1e-4f);
    CHECK_NEAR(where.z, 0.0f, 1e-4f);
}

D1_TEST(a_chain_three_deep_accumulates_in_order) {
    d1::Scene scene;
    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();
    const d1::EntityId c = scene.spawn();
    scene.add(a, d1::LocalTransform{ { .position = { 1.0f, 0.0f, 0.0f } } });
    scene.add(b, d1::LocalTransform{ { .position = { 0.0f, 1.0f, 0.0f } } });
    scene.add(c, d1::LocalTransform{ { .position = { 0.0f, 0.0f, 1.0f } } });
    REQUIRE(d1::set_parent(scene, b, a));
    REQUIRE(d1::set_parent(scene, c, b));

    d1::update_hierarchy(scene);

    const d1::Vec3 where = d1::world_position(scene, c);
    CHECK_NEAR(where.x, 1.0f, 1e-5f);
    CHECK_NEAR(where.y, 1.0f, 1e-5f);
    CHECK_NEAR(where.z, 1.0f, 1e-5f);
}

D1_TEST(children_come_out_right_whatever_order_they_were_created_in) {
    // The pass must sort parents before children itself. Creating the child
    // FIRST is the case that catches a walk that just iterates the store.
    d1::Scene scene;
    const d1::EntityId child  = scene.spawn();
    const d1::EntityId parent = scene.spawn();

    scene.add(child, d1::LocalTransform{ { .position = { 0.0f, 5.0f, 0.0f } } });
    scene.add(parent, d1::LocalTransform{ { .position = { 7.0f, 0.0f, 0.0f } } });
    REQUIRE(d1::set_parent(scene, child, parent));

    d1::update_hierarchy(scene);

    const d1::Vec3 where = d1::world_position(scene, child);
    CHECK_NEAR(where.x, 7.0f, 1e-5f);
    CHECK_NEAR(where.y, 5.0f, 1e-5f);
}

D1_TEST(a_transform_cannot_hold_what_a_matrix_can) {
    // THE FINDING, pinned down.
    //
    // Rotating a non-uniformly scaled parent shears the child, and a
    // position+rotation+scale triple has no way to express a shear. Measured
    // over 20,000 random pairs, composing two Transforms is off by up to 2.7
    // per element against the matrix answer — up to 1.98 metres of real
    // displacement. That is why WorldTransform holds a Mat4.
    //
    // This test exists so nobody "simplifies" it back to a Transform: it
    // asserts that the two genuinely disagree, and that we match the matrix.
    d1::Scene scene;
    const d1::EntityId parent = scene.spawn();
    const d1::EntityId child  = scene.spawn();

    const d1::Transform parent_local{ .position = { 0.0f, 0.0f, 0.0f },
                                      .rotation = d1::quat_from_axis_z(d1::radians(45.0f)),
                                      .scale    = { 3.0f, 1.0f, 1.0f } };
    const d1::Transform child_local{ .position = { 1.0f, 0.0f, 0.0f },
                                     .rotation = d1::quat_from_axis_z(d1::radians(45.0f)),
                                     .scale    = { 1.0f, 1.0f, 1.0f } };

    scene.add(parent, d1::LocalTransform{ parent_local });
    scene.add(child, d1::LocalTransform{ child_local });
    REQUIRE(d1::set_parent(scene, child, parent));

    d1::update_hierarchy(scene);

    // What we produce must equal the matrix answer, which is the correct one.
    const d1::Mat4 exact = d1::to_matrix(parent_local) * d1::to_matrix(child_local);
    REQUIRE(scene.get<d1::WorldTransform>(child) != nullptr);
    check_matrices_match(scene.get<d1::WorldTransform>(child)->matrix, exact, 1e-4f,
                         "world matrix equals the matrix composition");

    // And the Transform route really is different here — if this ever stops
    // being true the test above has stopped proving anything.
    const d1::Mat4 via_transform = d1::to_matrix(parent_local * child_local);
    float worst = 0.0f;
    for (size_t c = 0; c < 4; ++c) {
        worst = d1::max(worst, std::fabs(via_transform[c].x - exact[c].x));
        worst = d1::max(worst, std::fabs(via_transform[c].y - exact[c].y));
        worst = d1::max(worst, std::fabs(via_transform[c].z - exact[c].z));
    }
    CHECK_GT(worst, 0.1f);
}

D1_TEST(uniform_scale_is_the_case_where_both_routes_agree) {
    // The other half of the finding: with uniform scale there is no shear, and
    // Transform composition is exact. Worth pinning so the rule is remembered
    // as "non-uniform scale" and not as "scale".
    const d1::Transform parent{ .position = { 2.0f, 0.0f, 0.0f },
                                .rotation = d1::quat_from_axis_y(d1::radians(30.0f)),
                                .scale    = { 2.0f, 2.0f, 2.0f } };
    const d1::Transform child{ .position = { 0.0f, 1.0f, 0.0f },
                               .rotation = d1::quat_from_axis_x(d1::radians(50.0f)),
                               .scale    = { 0.5f, 0.5f, 0.5f } };

    check_matrices_match(d1::to_matrix(parent * child),
                         d1::to_matrix(parent) * d1::to_matrix(child), 1e-4f,
                         "uniform scale composes exactly either way");
}

D1_TEST(an_entity_cannot_become_its_own_ancestor) {
    d1::Scene scene;
    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();
    const d1::EntityId c = scene.spawn();

    CHECK(!d1::set_parent(scene, a, a));           // itself

    REQUIRE(d1::set_parent(scene, b, a));
    REQUIRE(d1::set_parent(scene, c, b));
    CHECK(!d1::set_parent(scene, a, c));           // would close the loop
    CHECK(!d1::set_parent(scene, a, b));           // and the shorter one

    // The refusal changed nothing: a is still a root.
    CHECK(!d1::parent_of(scene, a).valid());
}

D1_TEST(set_parent_refuses_dead_entities) {
    d1::Scene scene;
    const d1::EntityId alive = scene.spawn();
    const d1::EntityId dead  = scene.spawn();
    scene.destroy(dead);

    CHECK(!d1::set_parent(scene, alive, dead));
    CHECK(!d1::set_parent(scene, dead, alive));
    CHECK(!d1::parent_of(scene, alive).valid());
}

D1_TEST(destroy_tree_takes_the_whole_subtree) {
    d1::Scene scene;
    const d1::EntityId root  = scene.spawn();
    const d1::EntityId left  = scene.spawn();
    const d1::EntityId right = scene.spawn();
    const d1::EntityId leaf  = scene.spawn();
    const d1::EntityId other = scene.spawn();     // not part of the tree

    REQUIRE(d1::set_parent(scene, left, root));
    REQUIRE(d1::set_parent(scene, right, root));
    REQUIRE(d1::set_parent(scene, leaf, left));

    CHECK_EQ(d1::destroy_tree(scene, root), size_t(4));
    CHECK(!scene.alive(root));
    CHECK(!scene.alive(left));
    CHECK(!scene.alive(right));
    CHECK(!scene.alive(leaf));
    CHECK(scene.alive(other));                    // and nothing else
}

D1_TEST(destroying_a_parent_the_plain_way_collects_the_children_next_update) {
    // Scene::destroy knows nothing about parenting, so the children survive the
    // call itself. update_hierarchy is what finishes the job — which is how
    // both routes end in the same place.
    d1::Scene scene;
    const d1::EntityId parent = scene.spawn();
    const d1::EntityId child  = scene.spawn();
    const d1::EntityId grand  = scene.spawn();
    scene.add(parent, d1::LocalTransform{});
    scene.add(child, d1::LocalTransform{});
    scene.add(grand, d1::LocalTransform{});
    REQUIRE(d1::set_parent(scene, child, parent));
    REQUIRE(d1::set_parent(scene, grand, child));

    scene.destroy(parent);
    CHECK(scene.alive(child));                    // still there, for now

    d1::update_hierarchy(scene);
    CHECK(!scene.alive(child));
    CHECK(!scene.alive(grand));                   // the whole way down
    CHECK(scene.empty());
}

D1_TEST(clearing_a_parent_leaves_the_child_where_its_local_transform_says) {
    d1::Scene scene;
    const d1::EntityId parent = scene.spawn();
    const d1::EntityId child  = scene.spawn();
    scene.add(parent, d1::LocalTransform{ { .position = { 50.0f, 0.0f, 0.0f } } });
    scene.add(child, d1::LocalTransform{ { .position = { 0.0f, 3.0f, 0.0f } } });
    REQUIRE(d1::set_parent(scene, child, parent));

    d1::update_hierarchy(scene);
    CHECK_NEAR(d1::world_position(scene, child).x, 50.0f, 1e-5f);

    d1::clear_parent(scene, child);
    d1::update_hierarchy(scene);

    // Local transform kept, so it snaps back to it. Documented, not accidental.
    const d1::Vec3 where = d1::world_position(scene, child);
    CHECK_NEAR(where.x, 0.0f, 1e-5f);
    CHECK_NEAR(where.y, 3.0f, 1e-5f);
    CHECK(scene.alive(child));
}

D1_TEST(a_cycle_that_gets_in_anyway_does_not_hang_the_frame) {
    // set_parent refuses to create one, so this forces the bad state directly —
    // the backstop is worth having because a hung frame is far worse than a
    // wrong transform, and much harder to diagnose.
    d1::Scene scene;
    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();
    scene.add(a, d1::LocalTransform{ { .position = { 1.0f, 0.0f, 0.0f } } });
    scene.add(b, d1::LocalTransform{ { .position = { 0.0f, 1.0f, 0.0f } } });

    scene.add(a, d1::Parent{ b });      // straight past set_parent
    scene.add(b, d1::Parent{ a });

    d1::update_hierarchy(scene);        // must return

    CHECK(scene.get<d1::WorldTransform>(a) != nullptr);
    CHECK(scene.get<d1::WorldTransform>(b) != nullptr);
    CHECK(scene.alive(a));
    CHECK(scene.alive(b));
}

D1_TEST(is_ancestor_of_reads_the_way_it_is_named) {
    d1::Scene scene;
    const d1::EntityId a = scene.spawn();
    const d1::EntityId b = scene.spawn();
    const d1::EntityId c = scene.spawn();
    REQUIRE(d1::set_parent(scene, b, a));
    REQUIRE(d1::set_parent(scene, c, b));

    CHECK(d1::is_ancestor_of(scene, a, c));     // grandparent counts
    CHECK(d1::is_ancestor_of(scene, b, c));
    CHECK(d1::is_ancestor_of(scene, c, c));     // and so does itself
    CHECK(!d1::is_ancestor_of(scene, c, a));    // but not the other way
}

D1_TEST(an_entity_with_no_local_transform_is_left_alone) {
    d1::Scene scene;
    const d1::EntityId bare = scene.spawn();
    d1::update_hierarchy(scene);
    CHECK(scene.get<d1::WorldTransform>(bare) == nullptr);
    CHECK(scene.alive(bare));
}
