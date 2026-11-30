// tests/render2d/tilemap_test.cpp
//
// A tilemap is mostly two pieces of arithmetic — which cell is under a point,
// and which cells a rectangle touches — wrapped around a vector. All of it is
// checked here with no window.
//
// The culling is the part worth being careful about, and the care is a
// particular shape: it is **not** checked against a hand-written expected
// range, because a hand-written range encodes what the code does. It is checked
// against asking every cell whether it overlaps, which is a second, independent
// route to the same answer — the one the scratchpad proof used before any of
// this was written. That proof is also why the property being asserted is
// "never leaves a visible cell out, never more than one cell too many" rather
// than "is exactly right": two routes through float do not agree on a boundary,
// and demanding they do would be demanding something impossible and calling the
// result a test.
//
// Whether a tilemap appears on screen is judged by looking at
// examples/15_tilemap, the same split as every other renderer here.

#include "d1/core/random.h"
#include "d1/gfx/texture.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/texture_atlas.h"
#include "d1/render2d/tilemap.h"
#include "tests/test.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <vector>

using d1::Vec2;
using d1::Vec4;
using d1::render2d::empty_tile;
using d1::render2d::TileCoord;
using d1::render2d::Tilemap;
using d1::render2d::TileRange;
using d1::render2d::tile_containing;
using d1::render2d::tile_range;

namespace {

// The second route: ask every cell whether it really overlaps the view. This is
// what the arithmetic has to agree with, and it is deliberately the slow,
// obvious version with no cleverness to get wrong.
TileRange overlapping_cells(Vec2 origin, Vec2 tile_size, int width, int height, Vec2 view_min,
                            Vec2 view_max) {
    int  x0 = width, y0 = height, x1 = 0, y1 = 0;
    bool any = false;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const float min_x = origin.x + float(x) * tile_size.x;
            const float min_y = origin.y + float(y) * tile_size.y;
            const float max_x = min_x + tile_size.x;
            const float max_y = min_y + tile_size.y;
            if (!(min_x < view_max.x && max_x > view_min.x && min_y < view_max.y
                  && max_y > view_min.y)) {
                continue;
            }
            any = true;
            x0  = std::min(x0, x);
            y0  = std::min(y0, y);
            x1  = std::max(x1, x + 1);
            y1  = std::max(y1, y + 1);
        }
    }
    return any ? TileRange{ x0, y0, x1, y1 } : TileRange{};
}

// How much of a cell the view really covers, as a fraction of the cell. Used to
// judge whether a cell the arithmetic left out was worth anything.
float overlap_fraction(Vec2 origin, Vec2 tile_size, int x, int y, Vec2 view_min, Vec2 view_max) {
    const float min_x = origin.x + float(x) * tile_size.x;
    const float min_y = origin.y + float(y) * tile_size.y;
    const float wide  = std::min(min_x + tile_size.x, view_max.x) - std::max(min_x, view_min.x);
    const float tall  = std::min(min_y + tile_size.y, view_max.y) - std::max(min_y, view_min.y);
    return std::min(wide / tile_size.x, tall / tile_size.y);
}

// A texture that is never bound: default construction makes no GL calls, and
// nothing below does anything with it but compare its address and take its
// size, which is zero. Same trick as the sprite batch's tests.
d1::gfx::Texture2D dummy_texture;

d1::render2d::TextureAtlas dummy_atlas() {
    return d1::render2d::TextureAtlas::from_grid(dummy_texture, 16, 16);
}

}  // namespace

// ------------------------------------------------------- which cell is here

D1_TEST(a_position_lands_in_the_cell_that_contains_it) {
    const Vec2 origin{ 0.0f, 0.0f };
    const Vec2 size{ 32.0f, 32.0f };

    CHECK_EQ(tile_containing(origin, size, { 0.0f, 0.0f }).x, 0);
    CHECK_EQ(tile_containing(origin, size, { 31.9f, 31.9f }).x, 0);
    CHECK_EQ(tile_containing(origin, size, { 32.0f, 0.0f }).x, 1);
    CHECK_EQ(tile_containing(origin, size, { 96.5f, 0.0f }).x, 3);

    // y is the same arithmetic, and is checked separately because a copy-paste
    // that uses x twice passes every test that only looks at x.
    CHECK_EQ(tile_containing(origin, size, { 0.0f, 96.5f }).y, 3);
    CHECK_EQ(tile_containing(origin, size, { 0.0f, 32.0f }).y, 1);
}

D1_TEST(cells_left_of_the_origin_are_negative_rather_than_doubled) {
    // The one that truncation gets wrong. int(-16.0f / 32.0f) is 0, which puts
    // the cell left of the origin and the cell right of it in the same cell —
    // so a map drawn either side of its origin comes out with one double-width
    // column down the middle, and nothing else looks wrong.
    const Vec2 origin{ 0.0f, 0.0f };
    const Vec2 size{ 32.0f, 32.0f };

    CHECK_EQ(tile_containing(origin, size, { -0.5f, -0.5f }).x, -1);
    CHECK_EQ(tile_containing(origin, size, { -0.5f, -0.5f }).y, -1);
    CHECK_EQ(tile_containing(origin, size, { -16.0f, 0.0f }).x, -1);
    CHECK_EQ(tile_containing(origin, size, { -32.0f, 0.0f }).x, -1);
    CHECK_EQ(tile_containing(origin, size, { -32.5f, 0.0f }).x, -2);
    CHECK_EQ(tile_containing(origin, size, { -48.0f, 0.0f }).x, -2);
}

D1_TEST(the_origin_moves_the_whole_lattice) {
    const Vec2 origin{ -100.0f, 250.0f };
    const Vec2 size{ 10.0f, 25.0f };

    CHECK_EQ(tile_containing(origin, size, { -100.0f, 250.0f }).x, 0);
    CHECK_EQ(tile_containing(origin, size, { -100.0f, 250.0f }).y, 0);
    CHECK_EQ(tile_containing(origin, size, { -91.0f, 274.0f }).x, 0);
    CHECK_EQ(tile_containing(origin, size, { -90.0f, 275.0f }).x, 1);
    CHECK_EQ(tile_containing(origin, size, { -90.0f, 275.0f }).y, 1);
    CHECK_EQ(tile_containing(origin, size, { -101.0f, 249.0f }).x, -1);
    CHECK_EQ(tile_containing(origin, size, { -101.0f, 249.0f }).y, -1);
}

D1_TEST(a_position_that_is_not_a_number_has_no_cell) {
    const Vec2 origin{ 0.0f, 0.0f };
    const Vec2 size{ 32.0f, 32.0f };
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    // The point of these is that the cast inside is undefined behaviour for
    // every one of them, which on this machine returns INT_MIN quietly. What
    // they must produce is a coordinate no map can contain — never a crash,
    // and never something that passes in_bounds().
    Tilemap map;
    map.create(64, 64, size);

    const TileCoord none = tile_containing(origin, size, { nan, nan });
    CHECK(!map.in_bounds(none.x, none.y));
    // The exact answer, not just "somewhere outside". NaN and negative
    // infinity take the same branch and must give the same coordinate; testing
    // only in_bounds() let a removed guard pass, because the answer it left
    // behind was out of bounds too.
    CHECK_EQ(none.x, -d1::render2d::tile_coord_limit);
    CHECK_EQ(none.y, -d1::render2d::tile_coord_limit);

    const TileCoord far_out = tile_containing(origin, size, { 1e30f, -1e30f });
    CHECK(!map.in_bounds(far_out.x, far_out.y));
    CHECK(far_out.x <= d1::render2d::tile_coord_limit);
    CHECK(far_out.y >= -d1::render2d::tile_coord_limit);

    const TileCoord endless = tile_containing(origin, size, { inf, -inf });
    CHECK(!map.in_bounds(endless.x, endless.y));

    // And a tile size of zero would divide by it.
    CHECK_EQ(tile_containing(origin, { 0.0f, 0.0f }, { 50.0f, 50.0f }).x, 0);
}

// -------------------------------------------------------- which cells are in view

D1_TEST(a_view_over_the_whole_map_sees_the_whole_map) {
    const TileRange range = tile_range({ 0.0f, 0.0f }, { 32.0f, 32.0f }, 10, 8, { -1000.0f, -1000.0f },
                                       { 1000.0f, 1000.0f });
    CHECK_EQ(range.x0, 0);
    CHECK_EQ(range.y0, 0);
    CHECK_EQ(range.x1, 10);
    CHECK_EQ(range.y1, 8);
    CHECK_EQ(range.count(), 80);
    CHECK(!range.empty());
}

D1_TEST(a_view_lined_up_with_the_cells_is_exactly_tight) {
    // The common case, and the one that would quietly cost a column and a row
    // every frame if the range were built by flooring and adding one: a camera
    // sitting on a cell boundary. Cells 2..5 across and 1..3 down, and nothing
    // else.
    const TileRange range = tile_range({ 0.0f, 0.0f }, { 32.0f, 32.0f }, 20, 20,
                                       { 64.0f, 32.0f }, { 192.0f, 128.0f });
    CHECK_EQ(range.x0, 2);
    CHECK_EQ(range.x1, 6);
    CHECK_EQ(range.y0, 1);
    CHECK_EQ(range.y1, 4);
    CHECK_EQ(range.width(), 4);
    CHECK_EQ(range.height(), 3);
}

D1_TEST(a_view_off_the_map_sees_nothing) {
    const Vec2 origin{ 0.0f, 0.0f };
    const Vec2 size{ 32.0f, 32.0f };

    const TileRange left = tile_range(origin, size, 10, 10, { -500.0f, 0.0f }, { -100.0f, 100.0f });
    CHECK(left.empty());
    CHECK_EQ(left.count(), 0);

    const TileRange right = tile_range(origin, size, 10, 10, { 400.0f, 0.0f }, { 900.0f, 100.0f });
    CHECK(right.empty());

    const TileRange below = tile_range(origin, size, 10, 10, { 0.0f, 400.0f }, { 100.0f, 900.0f });
    CHECK(below.empty());
}

D1_TEST(a_view_hanging_over_an_edge_is_clipped_to_the_map) {
    const TileRange range = tile_range({ 0.0f, 0.0f }, { 32.0f, 32.0f }, 10, 10,
                                       { -100.0f, -100.0f }, { 100.0f, 64.0f });
    CHECK_EQ(range.x0, 0);
    CHECK_EQ(range.y0, 0);
    CHECK_EQ(range.x1, 4);   // 100 / 32 = 3.125, so cell 3 is the last touched
    CHECK_EQ(range.y1, 2);   // 64 is exactly the boundary, so cell 2 is not
}

D1_TEST(a_nonsense_view_sees_nothing_rather_than_being_repaired) {
    const Vec2 origin{ 0.0f, 0.0f };
    const Vec2 size{ 32.0f, 32.0f };
    const float nan = std::numeric_limits<float>::quiet_NaN();

    // Corners the wrong way round. A view that arrived inside out is a bug
    // upstream, and quietly swapping them would hide it.
    CHECK(tile_range(origin, size, 10, 10, { 200.0f, 0.0f }, { 100.0f, 100.0f }).empty());
    CHECK(tile_range(origin, size, 10, 10, { 0.0f, 200.0f }, { 100.0f, 100.0f }).empty());

    // Not a number anywhere in it.
    CHECK(tile_range(origin, size, 10, 10, { nan, 0.0f }, { 100.0f, 100.0f }).empty());
    CHECK(tile_range(origin, size, 10, 10, { 0.0f, 0.0f }, { nan, 100.0f }).empty());

    // And a map or a tile with no size.
    CHECK(tile_range(origin, size, 0, 10, { 0.0f, 0.0f }, { 100.0f, 100.0f }).empty());
    CHECK(tile_range(origin, { 0.0f, 32.0f }, 10, 10, { 0.0f, 0.0f }, { 100.0f, 100.0f }).empty());

    // A view far larger than any float arithmetic can resolve still answers
    // with the map rather than undefined behaviour in the cast.
    const TileRange huge =
        tile_range(origin, size, 10, 10, { -1e30f, -1e30f }, { 1e30f, 1e30f });
    CHECK_EQ(huge.x1, 10);
    CHECK_EQ(huge.y1, 10);
}

D1_TEST(a_map_whose_origin_is_not_a_number_sees_nothing) {
    // The view here is perfectly ordinary; it is the *map* that is broken. The
    // subtraction then makes every quotient NaN, which is the only route by
    // which NaN reaches the cast inside tile_range -- a NaN view is rejected
    // one line earlier. Found by a mutation escaping, not by writing tests.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const Vec2  size{ 32.0f, 32.0f };
    const Vec2  view_min{ 0.0f, 0.0f };
    const Vec2  view_max{ 100.0f, 100.0f };

    CHECK(tile_range({ nan, 0.0f }, size, 10, 10, view_min, view_max).empty());
    CHECK(tile_range({ 0.0f, nan }, size, 10, 10, view_min, view_max).empty());
    CHECK(tile_range({ nan, nan }, size, 10, 10, view_min, view_max).empty());

    // An infinite origin gives an infinite quotient rather than a NaN one, and
    // must not reach the cast either -- from both directions, because they
    // land on opposite branches.
    CHECK(tile_range({ inf, inf }, size, 10, 10, view_min, view_max).empty());
    CHECK(tile_range({ -inf, -inf }, size, 10, 10, view_min, view_max).empty());

    // And a tile size that is not a number.
    CHECK(tile_range({ 0.0f, 0.0f }, { nan, 32.0f }, 10, 10, view_min, view_max).empty());
}

D1_TEST(the_range_never_leaves_out_a_cell_that_can_be_seen) {
    // The scratchpad proof, kept. Every case is checked against asking each
    // cell directly, and the two properties asserted are the ones that proof
    // showed were the achievable ones:
    //
    //   1. every cell the slow route calls visible is in the range
    //   2. the range is never more than one cell larger per side
    //
    // A quarter of the views are deliberately snapped onto a cell boundary,
    // because that is the only place the two routes can disagree at all.
    d1::Random rng(0x51de51deULL);

    int cases = 0;
    int slack_cases = 0;
    float worst_left_out = 0.0f;

    for (int i = 0; i < 4000; ++i) {
        const Vec2 size{ rng.range(0.5f, 40.0f), rng.range(0.5f, 40.0f) };
        const Vec2 origin{ rng.range(-200.0f, 200.0f), rng.range(-200.0f, 200.0f) };
        const int  width  = rng.range_int(1, 12);
        const int  height = rng.range_int(1, 12);

        Vec2 view_min{ rng.range(-200.0f, 200.0f), rng.range(-200.0f, 200.0f) };
        Vec2 view_max{ view_min.x + rng.range(0.0f, 300.0f),
                       view_min.y + rng.range(0.0f, 300.0f) };
        if (rng.chance(0.25f)) {
            view_min.x = origin.x + float(rng.range_int(-2, width + 2)) * size.x;
            view_max.x = origin.x + float(rng.range_int(-2, width + 2)) * size.x;
            if (view_max.x < view_min.x) std::swap(view_min.x, view_max.x);
        }
        if (rng.chance(0.25f)) {
            view_min.y = origin.y + float(rng.range_int(-2, height + 2)) * size.y;
            view_max.y = origin.y + float(rng.range_int(-2, height + 2)) * size.y;
            if (view_max.y < view_min.y) std::swap(view_min.y, view_max.y);
        }

        const TileRange fast = tile_range(origin, size, width, height, view_min, view_max);
        const TileRange slow = overlapping_cells(origin, size, width, height, view_min, view_max);
        ++cases;

        if (slow.empty()) continue;

        // 1. Nothing visible was left out. A cell that is left out is a hole in
        //    the map at the edge of the screen — so when one is, the test asks
        //    how much of it was really showing before failing, since a sliver
        //    a ten-thousandth of a pixel wide is the slow route being wrong
        //    rather than the fast one.
        for (int y = slow.y0; y < slow.y1; ++y) {
            for (int x = slow.x0; x < slow.x1; ++x) {
                if (fast.contains(x, y)) continue;
                const float fraction = overlap_fraction(origin, size, x, y, view_min, view_max);
                worst_left_out = std::max(worst_left_out, fraction);
            }
        }

        // 2. ...and it is not loose either.
        const int slack = std::max(std::max(slow.x0 - fast.x0, fast.x1 - slow.x1),
                                   std::max(slow.y0 - fast.y0, fast.y1 - slow.y1));
        CHECK(slack <= 1);
        if (slack > 0) ++slack_cases;
    }

    CHECK_EQ(cases, 4000);
    // Nothing worth a pixel was ever left out: the worst is a ten-thousandth of
    // a cell, which is 0.003 of a pixel at 32 pixels a tile.
    CHECK(worst_left_out < 1e-4f);
    // And the boundary cases really did happen, so the two checks above were
    // exercised rather than skipped past.
    CHECK(slack_cases > 0);
}

// ------------------------------------------------------------------- the map

D1_TEST(a_map_with_no_size_is_not_a_map) {
    Tilemap map;
    CHECK(!map.ok());
    CHECK_EQ(map.layer_count(), 0);

    map.create(0, 10, { 32.0f, 32.0f });
    CHECK(!map.ok());
    // A layer cannot be added to it, and asking does not crash.
    CHECK_EQ(map.add_layer("ground"), -1);
    CHECK_EQ(map.layer_count(), 0);

    map.create(10, 10, { 0.0f, 32.0f });
    CHECK(!map.ok());

    // Every reader answers safely on it.
    CHECK_EQ(map.tile(0, 0, 0), empty_tile);
    CHECK(!map.in_bounds(0, 0));
    CHECK(map.visible_range({ -1e3f, -1e3f }, { 1e3f, 1e3f }).empty());
}

D1_TEST(cells_keep_what_they_are_given_and_start_empty) {
    Tilemap map;
    map.create(8, 5, { 32.0f, 32.0f });
    REQUIRE(map.ok());

    const int ground = map.add_layer("ground", 0);
    REQUIRE_EQ(ground, 0);
    CHECK_EQ(map.layer_count(), 1);
    CHECK_EQ(map.layer_name(ground), "ground");

    // A new layer is empty everywhere, not zero everywhere — zero is a real
    // tile.
    for (int y = 0; y < 5; ++y) {
        for (int x = 0; x < 8; ++x) CHECK_EQ(map.tile(ground, x, y), empty_tile);
    }

    map.set_tile(ground, 3, 2, 7);
    CHECK_EQ(map.tile(ground, 3, 2), 7);
    CHECK_EQ(map.tile(ground, 2, 3), empty_tile);   // not the transpose

    map.set_tile(ground, 0, 0, 0);
    CHECK_EQ(map.tile(ground, 0, 0), 0);

    // The far corner, which is where an off-by-one in the row stride lands.
    map.set_tile(ground, 7, 4, 99);
    CHECK_EQ(map.tile(ground, 7, 4), 99);
    CHECK_EQ(map.layer_tiles(ground).size(), size_t(40));
    CHECK_EQ(map.layer_tiles(ground)[39], 99);
    CHECK_EQ(map.layer_tiles(ground)[19], 7);       // row 2, column 3
}

D1_TEST(walking_off_the_map_is_allowed_and_answers_empty) {
    Tilemap map;
    map.create(4, 4, { 32.0f, 32.0f });
    const int layer = map.add_layer();
    map.fill(layer, { 0, 0, 4, 4 }, 5);

    CHECK_EQ(map.tile(layer, -1, 0), empty_tile);
    CHECK_EQ(map.tile(layer, 0, -1), empty_tile);
    CHECK_EQ(map.tile(layer, 4, 0), empty_tile);
    CHECK_EQ(map.tile(layer, 0, 4), empty_tile);
    CHECK_EQ(map.tile(layer, 1000000, 1000000), empty_tile);

    // Writing off the map changes nothing rather than corrupting a neighbour,
    // which is what a row-major index does when it is not checked: (-1, 2)
    // would be the last cell of row 1.
    map.set_tile(layer, -1, 2, 77);
    CHECK_EQ(map.tile(layer, 3, 1), 5);

    // A layer that is not a layer, too.
    CHECK_EQ(map.tile(9, 0, 0), empty_tile);
    map.set_tile(9, 0, 0, 3);
    CHECK_EQ(map.tile(layer, 0, 0), 5);
}

D1_TEST(filling_is_clipped_to_the_map) {
    Tilemap map;
    map.create(6, 6, { 16.0f, 16.0f });
    const int layer = map.add_layer();

    map.fill(layer, { -10, -10, 3, 2 }, 4);
    CHECK_EQ(map.tile(layer, 0, 0), 4);
    CHECK_EQ(map.tile(layer, 2, 1), 4);
    CHECK_EQ(map.tile(layer, 3, 1), empty_tile);
    CHECK_EQ(map.tile(layer, 2, 2), empty_tile);

    map.fill(layer, { 4, 4, 100, 100 }, 9);
    CHECK_EQ(map.tile(layer, 5, 5), 9);
    CHECK_EQ(map.tile(layer, 3, 3), empty_tile);

    // An inside-out range fills nothing.
    map.fill(layer, { 5, 5, 1, 1 }, 1);
    CHECK_EQ(map.tile(layer, 5, 5), 9);

    map.clear_layer(layer);
    CHECK_EQ(map.tile(layer, 0, 0), empty_tile);
    CHECK_EQ(map.tile(layer, 5, 5), empty_tile);
}

D1_TEST(a_whole_layer_can_be_handed_over_at_once) {
    Tilemap map;
    map.create(3, 2, { 8.0f, 8.0f });
    const int layer = map.add_layer();

    const std::vector<int> level = { 1, 2, 3, 4, 5, 6 };
    CHECK(map.set_layer_tiles(layer, level));
    CHECK_EQ(map.tile(layer, 0, 0), 1);
    CHECK_EQ(map.tile(layer, 2, 0), 3);
    CHECK_EQ(map.tile(layer, 0, 1), 4);
    CHECK_EQ(map.tile(layer, 2, 1), 6);

    // The wrong number of cells is refused whole. A half-written layer is worse
    // than an unwritten one, because it looks like it worked.
    const std::vector<int> too_few = { 9, 9 };
    CHECK(!map.set_layer_tiles(layer, too_few));
    CHECK_EQ(map.tile(layer, 0, 0), 1);

    const std::vector<int> too_many = { 9, 9, 9, 9, 9, 9, 9 };
    CHECK(!map.set_layer_tiles(layer, too_many));
    CHECK_EQ(map.tile(layer, 0, 0), 1);

    CHECK(!map.set_layer_tiles(7, level));
    CHECK(map.layer_tiles(7).empty());
}

D1_TEST(layers_are_separate_grids) {
    Tilemap map;
    map.create(4, 4, { 32.0f, 32.0f });
    const int ground = map.add_layer("ground", 0);
    const int trees  = map.add_layer("trees", 3);
    REQUIRE_EQ(trees, 1);

    map.set_tile(ground, 1, 1, 10);
    map.set_tile(trees, 1, 1, 20);
    CHECK_EQ(map.tile(ground, 1, 1), 10);
    CHECK_EQ(map.tile(trees, 1, 1), 20);

    CHECK_EQ(map.layer_sort(ground), 0);
    CHECK_EQ(map.layer_sort(trees), 3);
    CHECK(map.layer_visible(trees));
    map.set_layer_visible(trees, false);
    CHECK(!map.layer_visible(trees));
    CHECK(map.layer_visible(ground));

    map.set_layer_tint(trees, { 1.0f, 0.5f, 0.25f, 0.5f });
    CHECK_EQ(map.layer_tint(trees).y, 0.5f);
    CHECK_EQ(map.layer_tint(ground).y, 1.0f);

    map.set_layer_sort(ground, -5);
    CHECK_EQ(map.layer_sort(ground), -5);

    // And every one of them shrugs at an index that is not a layer.
    map.set_layer_visible(9, false);
    map.set_layer_tint(9, { 0.0f, 0.0f, 0.0f, 0.0f });
    map.set_layer_sort(9, 4);
    CHECK(!map.layer_visible(9));
    CHECK_EQ(map.layer_tint(9).x, 1.0f);
    CHECK_EQ(map.layer_sort(9), 0);
    CHECK_EQ(map.layer_name(9), "");
}

// --------------------------------------------------------------- the tileset

D1_TEST(a_tile_draws_as_itself_until_told_otherwise) {
    Tilemap map;
    map.create(4, 4, { 32.0f, 32.0f });

    CHECK_EQ(map.tile_frame(0), 0);
    CHECK_EQ(map.tile_frame(41), 41);
    CHECK_EQ(map.tile_type_count(), 0);

    // Naming one id must not renumber the ones below it, which is what a
    // resize that forgot to fill would do.
    map.set_tile_frame(3, 17);
    CHECK_EQ(map.tile_frame(3), 17);
    CHECK_EQ(map.tile_frame(0), 0);
    CHECK_EQ(map.tile_frame(1), 1);
    CHECK_EQ(map.tile_frame(2), 2);
    CHECK_EQ(map.tile_frame(4), 4);
    CHECK_EQ(map.tile_type_count(), 4);

    // This is what an animated tile does every frame.
    map.set_tile_frame(3, 18);
    CHECK_EQ(map.tile_frame(3), 18);

    CHECK_EQ(map.tile_info(3).frame, 18);
    CHECK(!map.tile_info(3).solid);
    CHECK_EQ(map.tile_info(500).frame, 500);

    // An id with no entry is its own group as well as its own frame. This was
    // a real bug: tile_info() built its answer as a two-element brace list, so
    // adding `group` between `frame` and `solid` silently made every
    // unregistered id group 0 — meaning every unknown tile autotiled as though
    // it were the same terrain as every other unknown tile.
    CHECK_EQ(map.tile_info(500).group, 500);
    CHECK_EQ(map.tile_info(3).group, 3);
    CHECK(!map.tile_info(500).autotiled);

    // An empty cell is not a tile id and must not be looked up as one.
    CHECK_EQ(map.tile_frame(empty_tile), empty_tile);
}

D1_TEST(solid_is_a_property_of_the_tile_not_the_cell) {
    Tilemap map;
    map.create(4, 4, { 32.0f, 32.0f });
    const int layer = map.add_layer();

    const int grass = 1;
    const int wall  = 2;
    map.set_solid(wall, true);

    CHECK(map.solid(wall));
    CHECK(!map.solid(grass));
    CHECK(!map.solid(empty_tile));

    map.set_tile(layer, 0, 0, grass);
    map.set_tile(layer, 1, 0, wall);
    CHECK(!map.solid_at(layer, 0, 0));
    CHECK(map.solid_at(layer, 1, 0));

    // Every cell holding that id, not just the one that was marked.
    map.set_tile(layer, 3, 3, wall);
    CHECK(map.solid_at(layer, 3, 3));

    // An empty cell, a cell off the map and a layer that is not one are all
    // not solid. "Outside the map is a wall" is a game's decision, not this
    // file's — a scrolling level and a single screen want opposite answers.
    CHECK(!map.solid_at(layer, 2, 2));
    CHECK(!map.solid_at(layer, -1, 0));
    CHECK(!map.solid_at(layer, 0, 99));
    CHECK(!map.solid_at(6, 1, 0));

    map.set_solid(wall, false);
    CHECK(!map.solid_at(layer, 1, 0));

    // Marking a tile solid must not have changed what it draws as.
    CHECK_EQ(map.tile_frame(wall), wall);
}

D1_TEST(an_absurd_tile_id_is_refused_rather_than_allocated) {
    Tilemap map;
    map.create(2, 2, { 32.0f, 32.0f });

    // Without the limit this asks for two billion entries.
    map.set_solid(2000000000, true);
    CHECK_EQ(map.tile_type_count(), 0);
    CHECK(!map.solid(2000000000));
    CHECK_EQ(map.tile_frame(2000000000), 2000000000);

    map.set_tile_frame(-4, 2);
    CHECK_EQ(map.tile_type_count(), 0);
}

// ------------------------------------------------------- where the cells are

D1_TEST(a_cell_knows_where_it_is_in_the_world) {
    Tilemap map;
    map.create(10, 10, { 32.0f, 16.0f }, { 100.0f, -50.0f });

    CHECK_EQ(map.tile_corner(0, 0).x, 100.0f);
    CHECK_EQ(map.tile_corner(0, 0).y, -50.0f);
    CHECK_EQ(map.tile_corner(2, 3).x, 164.0f);
    CHECK_EQ(map.tile_corner(2, 3).y, -2.0f);

    // The centre is what a sprite is placed at, since Sprite::centre is one.
    CHECK_EQ(map.tile_centre(0, 0).x, 116.0f);
    CHECK_EQ(map.tile_centre(0, 0).y, -42.0f);
    CHECK_EQ(map.tile_centre(2, 3).x, 180.0f);
    CHECK_EQ(map.tile_centre(2, 3).y, 6.0f);

    CHECK_EQ(map.world_size().x, 320.0f);
    CHECK_EQ(map.world_size().y, 160.0f);

    // And back again: the centre of a cell is in that cell.
    for (int y = 0; y < 10; ++y) {
        for (int x = 0; x < 10; ++x) {
            const TileCoord back = map.tile_at(map.tile_centre(x, y));
            CHECK_EQ(back.x, x);
            CHECK_EQ(back.y, y);
        }
    }

    // A corner belongs to the cell it starts, not the one before it.
    CHECK_EQ(map.tile_at(map.tile_corner(4, 6)).x, 4);
    CHECK_EQ(map.tile_at(map.tile_corner(4, 6)).y, 6);

    map.set_origin({ 0.0f, 0.0f });
    CHECK_EQ(map.tile_corner(0, 0).x, 0.0f);
    CHECK_EQ(map.tile_centre(1, 1).x, 48.0f);
}

// ------------------------------------------------------------------ drawing

D1_TEST(drawing_queues_the_visible_cells_and_nothing_else) {
    Tilemap map;
    map.create(100, 100, { 32.0f, 32.0f });
    const int layer = map.add_layer("ground", 2);
    map.fill(layer, { 0, 0, 100, 100 }, 1);

    d1::render2d::SpriteBatch     batch;
    const d1::render2d::TextureAtlas atlas = dummy_atlas();

    // A 10x5 cell view out of a ten-thousand cell map.
    const size_t drawn = map.draw(batch, atlas, { 0.0f, 0.0f }, { 320.0f, 160.0f });
    CHECK_EQ(drawn, size_t(50));
    CHECK_EQ(batch.queued(), size_t(50));
    CHECK_EQ(map.last_drawn(), size_t(50));
    CHECK_EQ(map.last_considered(), size_t(50));

    // An empty cell is looked at and not drawn, which is the difference
    // between the two counters.
    batch.clear();
    map.set_tile(layer, 0, 0, empty_tile);
    map.set_tile(layer, 9, 4, empty_tile);
    CHECK_EQ(map.draw(batch, atlas, { 0.0f, 0.0f }, { 320.0f, 160.0f }), size_t(48));
    CHECK_EQ(map.last_considered(), size_t(50));

    // "Any negative id draws nothing", which the reference says and nothing
    // asserted: a map that arrives at some other negative number gets a hole
    // rather than a tile read from before the start of the atlas.
    batch.clear();
    map.set_tile(layer, 1, 1, -7);
    map.set_tile(layer, 2, 1, -1000);
    CHECK_EQ(map.draw(batch, atlas, { 0.0f, 0.0f }, { 320.0f, 160.0f }), size_t(46));

    // A view off the map draws nothing at all.
    batch.clear();
    CHECK_EQ(map.draw(batch, atlas, { -9000.0f, -9000.0f }, { -8000.0f, -8000.0f }), size_t(0));
    CHECK_EQ(batch.queued(), size_t(0));
    CHECK_EQ(map.last_considered(), size_t(0));
}

D1_TEST(an_invisible_layer_is_not_drawn_and_an_empty_atlas_draws_nothing) {
    Tilemap map;
    map.create(10, 10, { 32.0f, 32.0f });
    const int ground = map.add_layer("ground", 0);
    const int roof   = map.add_layer("roof", 1);
    map.fill(ground, { 0, 0, 2, 2 }, 1);
    map.fill(roof, { 0, 0, 2, 2 }, 2);

    d1::render2d::SpriteBatch     batch;
    const d1::render2d::TextureAtlas atlas = dummy_atlas();
    const Vec2 view_min{ 0.0f, 0.0f };
    const Vec2 view_max{ 64.0f, 64.0f };

    CHECK_EQ(map.draw(batch, atlas, view_min, view_max), size_t(8));
    // Two layers of four cells each: the counters add up across layers rather
    // than reporting whichever one went in last.
    CHECK_EQ(map.last_drawn(), size_t(8));
    CHECK_EQ(map.last_considered(), size_t(8));

    batch.clear();
    map.set_layer_visible(roof, false);
    CHECK_EQ(map.draw(batch, atlas, view_min, view_max), size_t(4));
    CHECK_EQ(map.last_considered(), size_t(4));   // the hidden layer is not even walked

    // One layer on its own, which is how two tilesets would be drawn.
    batch.clear();
    map.set_layer_visible(roof, true);
    CHECK_EQ(map.draw_layer(batch, atlas, roof, view_min, view_max), size_t(4));
    CHECK_EQ(map.last_drawn(), size_t(4));
    CHECK_EQ(map.draw_layer(batch, atlas, 9, view_min, view_max), size_t(0));

    // An atlas with no texture draws nothing rather than queueing sprites that
    // would each break the batch.
    batch.clear();
    const d1::render2d::TextureAtlas no_texture = d1::render2d::TextureAtlas::from_size(64, 64);
    CHECK_EQ(map.draw(batch, no_texture, view_min, view_max), size_t(0));
    CHECK_EQ(batch.queued(), size_t(0));
}

// --------------------------------------------------------------- autotiling

D1_TEST(a_corner_only_counts_when_both_its_edges_are_there) {
    using d1::render2d::autotile_cull_corners;
    namespace r = d1::render2d;

    // The one rule the whole 47 rests on. With N missing, NW is behind an open
    // edge and cannot be seen, so it must be culled.
    CHECK_EQ(autotile_cull_corners(r::neighbour_nw), 0);
    // Only the corner goes. The edge beside it is still a neighbour, and an
    // earlier draft of this test asserted it away — which is the kind of thing
    // that would have been written into the code if the code had been written
    // to match the test.
    CHECK_EQ(autotile_cull_corners(r::neighbour_nw | r::neighbour_n), r::neighbour_n);
    CHECK_EQ(autotile_cull_corners(r::neighbour_nw | r::neighbour_w), r::neighbour_w);
    CHECK_EQ(autotile_cull_corners(r::neighbour_nw | r::neighbour_n | r::neighbour_w),
             r::neighbour_nw | r::neighbour_n | r::neighbour_w);

    // Each of the four corners, so a copy-paste that checks NW twice fails.
    CHECK_EQ(autotile_cull_corners(r::neighbour_ne | r::neighbour_n | r::neighbour_e),
             r::neighbour_ne | r::neighbour_n | r::neighbour_e);
    CHECK_EQ(autotile_cull_corners(r::neighbour_sw | r::neighbour_s | r::neighbour_w),
             r::neighbour_sw | r::neighbour_s | r::neighbour_w);
    CHECK_EQ(autotile_cull_corners(r::neighbour_se | r::neighbour_s | r::neighbour_e),
             r::neighbour_se | r::neighbour_s | r::neighbour_e);
    CHECK_EQ(autotile_cull_corners(r::neighbour_ne | r::neighbour_n), r::neighbour_n);
    CHECK_EQ(autotile_cull_corners(r::neighbour_se | r::neighbour_e), r::neighbour_e);

    // Edges are never culled, whatever the corners say.
    const std::uint8_t all_edges =
        r::neighbour_n | r::neighbour_e | r::neighbour_s | r::neighbour_w;
    CHECK_EQ(autotile_cull_corners(all_edges), all_edges);
    CHECK_EQ(autotile_cull_corners(255), 255);
}

D1_TEST(two_hundred_and_fifty_six_arrangements_are_forty_seven_tiles) {
    using d1::render2d::AutotileScheme;
    using d1::render2d::autotile_cull_corners;
    using d1::render2d::autotile_index;
    using d1::render2d::autotile_mask_for;

    // Counted rather than asserted from the number everyone quotes: walk all
    // 256 and collect the distinct answers.
    std::vector<std::uint8_t> distinct;
    for (int m = 0; m < 256; ++m) {
        const std::uint8_t canonical = autotile_cull_corners(static_cast<std::uint8_t>(m));
        if (std::find(distinct.begin(), distinct.end(), canonical) == distinct.end()) {
            distinct.push_back(canonical);
        }
    }
    CHECK_EQ(distinct.size(), size_t(d1::render2d::autotile_corner_tiles));
    CHECK_EQ(d1::render2d::autotile_corner_tiles, 47);

    // Derived a second, independent way: for each of the sixteen edge
    // combinations, every corner with both its edges present doubles the count.
    // The two routes agreeing is what makes 47 a fact rather than a memory.
    int counted = 0;
    for (int edges = 0; edges < 16; ++edges) {
        const bool up = (edges & 1) != 0, right = (edges & 2) != 0;
        const bool down = (edges & 4) != 0, left = (edges & 8) != 0;
        const int live = int(up && left) + int(up && right) + int(down && left)
                       + int(down && right);
        counted += 1 << live;
    }
    CHECK_EQ(counted, 47);

    // Culling is idempotent, or applying it twice would move a tile — which
    // shows up as one flickering corner and nothing else.
    for (int m = 0; m < 256; ++m) {
        const std::uint8_t once = autotile_cull_corners(static_cast<std::uint8_t>(m));
        CHECK_EQ(autotile_cull_corners(once), once);
    }

    // Every arrangement lands in range, and index and mask are inverses.
    for (int m = 0; m < 256; ++m) {
        const std::uint8_t mask  = static_cast<std::uint8_t>(m);
        const int          index = autotile_index(mask, AutotileScheme::Corners);
        CHECK(index >= 0 && index < 47);
        // The index's own arrangement must be this one, culled.
        CHECK_EQ(autotile_mask_for(index, AutotileScheme::Corners),
                 autotile_cull_corners(mask));
    }

    // ...and every one of the 47 is reachable, so no tile of the sheet is
    // stranded and none is drawn twice.
    std::vector<int> hit(47, 0);
    for (int m = 0; m < 256; ++m) {
        ++hit[size_t(autotile_index(static_cast<std::uint8_t>(m), AutotileScheme::Corners))];
    }
    for (int index = 0; index < 47; ++index) CHECK(hit[size_t(index)] > 0);
}

D1_TEST(the_sixteen_tile_scheme_is_the_four_bits_themselves) {
    using d1::render2d::AutotileScheme;
    using d1::render2d::autotile_index;
    using d1::render2d::autotile_mask_for;
    namespace r = d1::render2d;

    CHECK_EQ(d1::render2d::autotile_tile_count(AutotileScheme::Edges), 16);
    CHECK_EQ(d1::render2d::autotile_tile_count(AutotileScheme::Corners), 47);

    CHECK_EQ(autotile_index(0, AutotileScheme::Edges), 0);
    CHECK_EQ(autotile_index(r::neighbour_n, AutotileScheme::Edges), 1);
    CHECK_EQ(autotile_index(r::neighbour_e, AutotileScheme::Edges), 2);
    CHECK_EQ(autotile_index(r::neighbour_s, AutotileScheme::Edges), 4);
    CHECK_EQ(autotile_index(r::neighbour_w, AutotileScheme::Edges), 8);
    CHECK_EQ(autotile_index(255, AutotileScheme::Edges), 15);

    // The corner bits are not consulted at all, which is the difference
    // between the two schemes and the reason this one needs no table.
    CHECK_EQ(autotile_index(r::neighbour_nw | r::neighbour_se, AutotileScheme::Edges), 0);

    for (int index = 0; index < 16; ++index) {
        CHECK_EQ(autotile_index(autotile_mask_for(index, AutotileScheme::Edges),
                                AutotileScheme::Edges),
                 index);
    }

    // Out of range answers the empty arrangement rather than reading past a
    // table.
    CHECK_EQ(autotile_mask_for(-1, AutotileScheme::Edges), 0);
    CHECK_EQ(autotile_mask_for(16, AutotileScheme::Edges), 0);
    CHECK_EQ(autotile_mask_for(47, AutotileScheme::Corners), 0);
    CHECK_EQ(autotile_mask_for(9999, AutotileScheme::Corners), 0);
}

D1_TEST(a_cell_sees_the_neighbours_that_share_its_group) {
    namespace r = d1::render2d;
    Tilemap map;
    map.create(8, 8, { 32.0f, 32.0f });
    const int layer = map.add_layer();

    const int path = 5;
    // Half-open corners, not a position and a size: this is the 3x3 block
    // covering x 2..4 and y 2..4.
    map.fill(layer, { 2, 2, 5, 5 }, path);
    REQUIRE_EQ(map.tile(layer, 4, 4), path);
    REQUIRE_EQ(map.tile(layer, 5, 5), empty_tile);

    // A cell in the middle of the block has all eight.
    CHECK_EQ(map.neighbour_mask(layer, 3, 3), 255);

    // A cell on the block's top-left corner has E, S and SE only: the three
    // cells of the block that touch it.
    CHECK_EQ(map.neighbour_mask(layer, 2, 2),
             std::uint8_t(r::neighbour_e | r::neighbour_s | r::neighbour_se));

    // ...and its top-right corner mirrors that, which a copy-paste would not.
    CHECK_EQ(map.neighbour_mask(layer, 4, 2),
             std::uint8_t(r::neighbour_w | r::neighbour_s | r::neighbour_sw));

    // An empty cell has no group and therefore no neighbours.
    CHECK_EQ(map.neighbour_mask(layer, 0, 0), 0);

    // A lone cell of a different id next door does not count.
    map.set_tile(layer, 1, 3, 9);
    CHECK_EQ(map.neighbour_mask(layer, 2, 3) & r::neighbour_w, 0);

    // ...until it is put in the same group, which is what makes three grass
    // ids one terrain.
    map.set_tile_group(9, path);
    CHECK_EQ(map.neighbour_mask(layer, 2, 3) & r::neighbour_w, r::neighbour_w);
    CHECK_EQ(map.tile_group(9), path);
    CHECK_EQ(map.tile_group(path), path);   // an id is its own group by default
    CHECK_EQ(map.tile_group(1234), 1234);
}

D1_TEST(the_edge_of_the_map_can_count_either_way) {
    namespace r = d1::render2d;
    Tilemap map;
    map.create(4, 4, { 32.0f, 32.0f });
    const int layer = map.add_layer();
    map.fill(layer, { 0, 0, 4, 4 }, 3);

    // The top-left cell of a full map. With the outside counting as matching,
    // it looks exactly like a cell in the middle — which is what stops a
    // scrolling level drawing a border around itself.
    CHECK_EQ(map.neighbour_mask(layer, 0, 0, true), 255);

    // With the outside counting as different, it is a corner.
    CHECK_EQ(map.neighbour_mask(layer, 0, 0, false),
             std::uint8_t(r::neighbour_e | r::neighbour_s | r::neighbour_se));

    // And a cell in the middle does not care either way.
    CHECK_EQ(map.neighbour_mask(layer, 1, 1, true), map.neighbour_mask(layer, 1, 1, false));

    // A layer that is not one answers nothing rather than reading a null.
    CHECK_EQ(map.neighbour_mask(7, 0, 0), 0);
}

D1_TEST(an_autotiled_cell_draws_from_its_neighbours) {
    using d1::render2d::AutotileScheme;
    namespace r = d1::render2d;
    Tilemap map;
    map.create(8, 8, { 32.0f, 32.0f });
    const int layer = map.add_layer();

    const int path = 4;
    // A plain tile draws as its frame, autotiled or not — this is the before.
    map.set_tile(layer, 3, 3, path);
    CHECK_EQ(map.tile_frame_at(layer, 3, 3), path);
    CHECK(map.autotile(path) == nullptr);

    map.set_autotile(path, { .first_frame = 20, .scheme = AutotileScheme::Edges,
                             .outside_matches = false });
    REQUIRE(map.autotile(path) != nullptr);
    CHECK_EQ(map.autotile(path)->first_frame, 20);

    // Alone in the middle of the map: no neighbours, so the sheet's tile 0.
    CHECK_EQ(map.tile_frame_at(layer, 3, 3), 20);

    // One neighbour to the east gives bit 2 of the edge scheme.
    map.set_tile(layer, 4, 3, path);
    CHECK_EQ(map.tile_frame_at(layer, 3, 3), 20 + 2);
    CHECK_EQ(map.tile_frame_at(layer, 4, 3), 20 + 8);   // its neighbour is to the west

    // Autotiling replaces tile_frame() rather than combining with it, so an
    // animation frame set on the same id is simply not consulted.
    map.set_tile_frame(path, 99);
    CHECK_EQ(map.tile_frame(path), 99);
    CHECK_EQ(map.tile_frame_at(layer, 3, 3), 20 + 2);

    // ...and turning autotiling off hands the cell back to tile_frame().
    map.clear_autotile(path);
    CHECK(map.autotile(path) == nullptr);
    CHECK_EQ(map.tile_frame_at(layer, 3, 3), 99);

    // An empty cell draws nothing, and a cell off the map is empty.
    CHECK_EQ(map.tile_frame_at(layer, 0, 0), empty_tile);
    CHECK_EQ(map.tile_frame_at(layer, -1, 0), empty_tile);
    CHECK_EQ(map.tile_frame_at(9, 3, 3), empty_tile);
}

D1_TEST(what_is_drawn_is_what_tile_frame_at_says) {
    // The renderer and the question a test can ask must be the same question.
    // They were not in step 15 — draw() had its own copy of tile_centre()'s
    // arithmetic, and a mutation moved every drawn tile half a cell without
    // failing anything. This pins the same seam for autotiling.
    using d1::render2d::AutotileScheme;
    Tilemap map;
    map.create(6, 6, { 32.0f, 32.0f });
    const int layer = map.add_layer();

    const int wall = 2;
    map.set_autotile(wall, { .first_frame = 0, .scheme = AutotileScheme::Corners,
                             .outside_matches = false });
    map.fill(layer, { 1, 1, 4, 4 }, wall);

    d1::render2d::SpriteBatch        batch;
    const d1::render2d::TextureAtlas atlas = dummy_atlas();
    const size_t drawn = map.draw(batch, atlas, { 0.0f, 0.0f }, { 192.0f, 192.0f });
    CHECK_EQ(drawn, size_t(9));
    CHECK_EQ(batch.queued(), size_t(9));

    // The nine cells of the block are not all the same tile: the middle one is
    // surrounded, the four sides each have three neighbours, the four corners
    // have two. If drawing used one frame for all of them, autotiling would be
    // doing nothing and this would still pass on the counts alone.
    std::vector<int> frames;
    for (int y = 1; y < 4; ++y) {
        for (int x = 1; x < 4; ++x) frames.push_back(map.tile_frame_at(layer, x, y));
    }
    REQUIRE_EQ(frames.size(), size_t(9));

    std::vector<int> distinct = frames;
    std::sort(distinct.begin(), distinct.end());
    distinct.erase(std::unique(distinct.begin(), distinct.end()), distinct.end());
    CHECK_EQ(distinct.size(), size_t(9));   // a 3x3 block: nine different arrangements

    // The middle is the fully-surrounded tile, and the corners are not.
    CHECK_EQ(frames[4], d1::render2d::autotile_index(255, AutotileScheme::Corners));
    CHECK(frames[0] != frames[4]);
    CHECK(frames[2] != frames[0]);   // top-left and top-right are mirror images, not equal
}

D1_TEST(the_edge_of_the_map_reaches_the_tile_that_is_drawn) {
    // neighbour_mask() is tested against both settings directly, but nothing
    // checked that an Autotile's own `outside_matches` ever reaches the cell
    // being drawn. A mutation that passed `true` regardless escaped, and this
    // is the wiring it walked through.
    using d1::render2d::AutotileScheme;
    Tilemap map;
    map.create(3, 3, { 32.0f, 32.0f });
    const int layer = map.add_layer();
    const int wall  = 6;
    map.fill(layer, { 0, 0, 3, 3 }, wall);

    map.set_autotile(wall, { .first_frame = 0, .scheme = AutotileScheme::Corners,
                             .outside_matches = true });
    // With the outside counting as the same terrain, every cell of a full map
    // looks surrounded, so all nine draw the same tile.
    const int surrounded = d1::render2d::autotile_index(255, AutotileScheme::Corners);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) CHECK_EQ(map.tile_frame_at(layer, x, y), surrounded);
    }

    map.set_autotile(wall, { .first_frame = 0, .scheme = AutotileScheme::Corners,
                             .outside_matches = false });
    // With it counting as different, only the middle is surrounded and the
    // eight around it are edges and corners.
    CHECK_EQ(map.tile_frame_at(layer, 1, 1), surrounded);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            if (x == 1 && y == 1) continue;
            CHECK(map.tile_frame_at(layer, x, y) != surrounded);
        }
    }
}

D1_TEST(the_sprites_a_map_queues_are_the_cells_it_was_asked_for) {
    // Counting is not seeing. Every drawing test above checks how many sprites
    // a map queued; this one checks *which*, because two mutations passed the
    // counts while drawing the wrong picture — one put every tile half a cell
    // out of place, the other drew every cell from the per-id frame instead of
    // the per-cell one, so autotiling did nothing at all.
    using d1::render2d::AutotileScheme;
    Tilemap map;
    map.create(6, 6, { 32.0f, 32.0f });
    const int layer = map.add_layer();
    const int wall  = 3;
    map.set_autotile(wall, { .first_frame = 0, .scheme = AutotileScheme::Corners,
                             .outside_matches = false });
    map.fill(layer, { 1, 1, 4, 4 }, wall);

    // An atlas with a real size, so uv() answers something different per cell
    // rather than the whole-texture fallback. It logs about the size not
    // matching its texture, which is true and is the price of checking this
    // without a window.
    d1::render2d::TextureAtlas atlas = d1::render2d::TextureAtlas::from_grid(128, 128, 16, 16);
    atlas.set_texture(dummy_texture);
    REQUIRE_EQ(atlas.count(), 64);

    d1::render2d::SpriteBatch batch;
    REQUIRE_EQ(map.draw(batch, atlas, { 0.0f, 0.0f }, { 192.0f, 192.0f }), size_t(9));

    const std::span<const d1::render2d::Sprite> queued = batch.queued_sprites();
    REQUIRE_EQ(queued.size(), size_t(9));

    // Cells (1,1) through (3,3), in row-major order: exactly where the loop
    // walks, at exactly the centres tile_centre() names.
    size_t at = 0;
    for (int y = 1; y < 4; ++y) {
        for (int x = 1; x < 4; ++x) {
            const d1::render2d::Sprite& sprite = queued[at];
            CHECK_EQ(sprite.centre.x, map.tile_centre(x, y).x);
            CHECK_EQ(sprite.centre.y, map.tile_centre(x, y).y);
            CHECK_EQ(sprite.size.x, 32.0f);
            CHECK_EQ(sprite.size.y, 32.0f);

            // ...drawn from the cell's own answer, not its id's.
            const d1::Vec4 wanted = atlas.uv(map.tile_frame_at(layer, x, y));
            CHECK_EQ(sprite.uv_rect.x, wanted.x);
            CHECK_EQ(sprite.uv_rect.y, wanted.y);
            CHECK_EQ(sprite.uv_rect.z, wanted.z);
            CHECK_EQ(sprite.uv_rect.w, wanted.w);
            ++at;
        }
    }

    // And the nine really are nine different pictures, or the check above
    // would pass against a map that autotiled nothing.
    std::vector<float> corners;
    for (const d1::render2d::Sprite& sprite : queued) corners.push_back(sprite.uv_rect.x);
    std::sort(corners.begin(), corners.end());
    corners.erase(std::unique(corners.begin(), corners.end()), corners.end());
    CHECK(corners.size() > 1);
}
