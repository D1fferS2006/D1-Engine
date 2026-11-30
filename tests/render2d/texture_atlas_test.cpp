// tests/render2d/texture_atlas_test.cpp
//
// The atlas is arithmetic over a width and a height, not over a texture, which
// is what lets every line of it be checked here with no window and no driver.
//
// The half-texel inset is the part worth pinning down. It is invisible in the
// numbers and shows up on screen as a one-pixel seam of the neighbouring
// sprite along an edge — which looks like a texture bug rather than a maths
// one, so these assertions say exactly which texel each uv lands on.

#include "d1/render2d/texture_atlas.h"
#include "tests/test.h"

using d1::render2d::AtlasRegion;
using d1::render2d::TextureAtlas;

D1_TEST(an_empty_atlas_answers_safely) {
    TextureAtlas atlas;
    CHECK(atlas.empty());
    CHECK_EQ(atlas.count(), 0);
    CHECK(atlas.texture() == nullptr);

    // An index into an empty atlas must not read past the end of anything.
    const d1::Vec4 uv = atlas.uv(0);
    CHECK_EQ(uv.x, 0.0f);
    CHECK_EQ(uv.y, 0.0f);
    CHECK_EQ(uv.z, 1.0f);
    CHECK_EQ(uv.w, 1.0f);

    CHECK_EQ(atlas.region(0).width, 0);
    CHECK_EQ(atlas.region(-1).width, 0);
}

D1_TEST(a_grid_numbers_cells_left_to_right_then_down) {
    TextureAtlas atlas = TextureAtlas::from_grid(64, 32, 16, 16);

    REQUIRE_EQ(atlas.columns(), 4);
    REQUIRE_EQ(atlas.rows(), 2);
    REQUIRE_EQ(atlas.count(), 8);

    // Cell 0 is the top-left, cell 3 the top-right, cell 4 the start of the
    // second row. Anything else and a sprite sheet indexes wrongly everywhere.
    CHECK_EQ(atlas.region(0).x, 0);
    CHECK_EQ(atlas.region(0).y, 0);
    CHECK_EQ(atlas.region(3).x, 48);
    CHECK_EQ(atlas.region(3).y, 0);
    CHECK_EQ(atlas.region(4).x, 0);
    CHECK_EQ(atlas.region(4).y, 16);
    CHECK_EQ(atlas.region(7).x, 48);
    CHECK_EQ(atlas.region(7).y, 16);
}

D1_TEST(a_cell_that_would_hang_off_the_edge_is_not_a_cell) {
    // 30 wide holds one 16-wide column, not two. The second would start at 16
    // and run to 32, sampling two columns of texels that are not there.
    TextureAtlas atlas = TextureAtlas::from_grid(30, 30, 16, 16);
    CHECK_EQ(atlas.columns(), 1);
    CHECK_EQ(atlas.rows(), 1);
    CHECK_EQ(atlas.count(), 1);

    // And a sheet smaller than one cell holds none at all.
    TextureAtlas tiny = TextureAtlas::from_grid(8, 8, 16, 16);
    CHECK_EQ(tiny.count(), 0);
    CHECK_EQ(tiny.columns(), 0);
}

D1_TEST(a_grid_with_no_size_makes_no_cells) {
    TextureAtlas atlas = TextureAtlas::from_grid(0, 0, 16, 16);
    CHECK_EQ(atlas.count(), 0);

    // A cell size of zero would divide by zero working out the columns.
    TextureAtlas nonsense = TextureAtlas::from_grid(64, 64, 0, 16);
    CHECK_EQ(nonsense.count(), 0);
}

D1_TEST(adding_regions_by_hand_numbers_them_in_order) {
    TextureAtlas atlas = TextureAtlas::from_size(64, 64);

    CHECK_EQ(atlas.add({ 0, 0, 16, 16 }), 0);
    CHECK_EQ(atlas.add({ 16, 0, 16, 16 }), 1);
    CHECK_EQ(atlas.add({ 0, 16, 32, 8 }), 2);
    CHECK_EQ(atlas.count(), 3);

    CHECK_EQ(atlas.region(2).x, 0);
    CHECK_EQ(atlas.region(2).y, 16);
    CHECK_EQ(atlas.region(2).width, 32);
    CHECK_EQ(atlas.region(2).height, 8);

    // Added by hand means it is not a grid, and claiming otherwise would be a
    // lie a game could walk by row and column.
    CHECK_EQ(atlas.columns(), 0);
    CHECK_EQ(atlas.rows(), 0);
}

D1_TEST(a_grid_that_gains_a_region_stops_claiming_to_be_a_grid) {
    TextureAtlas atlas = TextureAtlas::from_grid(64, 64, 16, 16);
    REQUIRE_EQ(atlas.columns(), 4);
    atlas.add({ 0, 0, 3, 3 });
    CHECK_EQ(atlas.columns(), 0);
    CHECK_EQ(atlas.rows(), 0);
    CHECK_EQ(atlas.count(), 17);
}

// --------------------------------------------------------------- the inset

D1_TEST(the_inset_lands_on_the_first_and_last_texel_centres) {
    // A 32-wide sheet whose first cell covers texels 0..15. OpenGL puts texel
    // centres at (i + 0.5) / width, so the region's first centre is 0.5/32 and
    // its last is 15.5/32.
    TextureAtlas atlas = TextureAtlas::from_grid(32, 32, 16, 16);
    REQUIRE_EQ(atlas.count(), 4);

    const d1::Vec4 uv = atlas.uv(0);
    CHECK_NEAR(uv.x, 0.5f / 32.0f, 1e-7f);
    CHECK_NEAR(uv.y, 0.5f / 32.0f, 1e-7f);
    CHECK_NEAR(uv.z, 15.5f / 32.0f, 1e-7f);
    CHECK_NEAR(uv.w, 15.5f / 32.0f, 1e-7f);
}

D1_TEST(the_exact_edge_is_the_coordinate_that_bleeds) {
    // This is the reason uv() exists rather than uv_exact() alone. The exact
    // right edge of cell 0 is 16/32, which is the boundary between texel 15
    // and texel 16 — and texel 16 is the first texel of cell 1. A linear
    // sample of a boundary is half of each side, so the exact edge is
    // *precisely* the coordinate that mixes one sprite into the next.
    TextureAtlas atlas = TextureAtlas::from_grid(32, 32, 16, 16);

    const d1::Vec4 inset = atlas.uv(0);
    const d1::Vec4 exact = atlas.uv_exact(0);

    CHECK_NEAR(exact.z, 16.0f / 32.0f, 1e-7f);
    CHECK_LT(inset.z, exact.z);
    CHECK_NEAR(exact.z - inset.z, 0.5f / 32.0f, 1e-7f);

    // And the neighbour starts where the exact edge was, which is what makes
    // the two touch.
    CHECK_NEAR(atlas.uv_exact(1).x, exact.z, 1e-7f);
}

D1_TEST(the_inset_never_reaches_into_the_neighbouring_region) {
    // The general statement of the above, over a whole sheet: no cell's inset
    // range may overlap the next cell's texels at all.
    TextureAtlas atlas = TextureAtlas::from_grid(128, 16, 16, 16);
    REQUIRE_EQ(atlas.count(), 8);

    for (int cell = 0; cell + 1 < atlas.count(); ++cell) {
        const d1::Vec4 here = atlas.uv(cell);
        const d1::Vec4 next = atlas.uv(cell + 1);
        // A whole texel apart: half from each side of the shared edge.
        CHECK_LT(here.z, next.x);
        CHECK_NEAR(next.x - here.z, 1.0f / 128.0f, 1e-7f);
    }
}

D1_TEST(a_one_texel_region_insets_to_a_single_point) {
    // Both edges move half a texel inward, which for a one-texel region means
    // they meet in the middle. That is right: there is one texel to sample and
    // the whole region is its centre.
    TextureAtlas atlas = TextureAtlas::from_size(16, 16);
    atlas.add({ 7, 3, 1, 1 });

    const d1::Vec4 uv = atlas.uv(0);
    CHECK_NEAR(uv.x, uv.z, 1e-7f);
    CHECK_NEAR(uv.x, 7.5f / 16.0f, 1e-7f);
    CHECK_NEAR(uv.y, 3.5f / 16.0f, 1e-7f);
    CHECK_NEAR(uv.y, uv.w, 1e-7f);
}

D1_TEST(v_grows_downward_through_the_rows_as_uploaded) {
    // Row 0 of a sprite sheet is the top row as it was drawn, and it is also
    // the first row uploaded, which GL treats as v = 0. So a cell lower down
    // the sheet must have a *larger* v. Getting this backwards is the classic
    // upside-down sprite, and it is worth one assertion.
    TextureAtlas atlas = TextureAtlas::from_grid(64, 64, 16, 16);
    REQUIRE_EQ(atlas.rows(), 4);

    const d1::Vec4 top    = atlas.uv(0);              // top-left cell
    const d1::Vec4 bottom = atlas.uv(atlas.count() - 1);  // bottom-right cell

    CHECK_LT(top.y, bottom.y);
    CHECK_LT(top.w, bottom.w);
}

D1_TEST(exact_uvs_are_the_region_edges_with_nothing_added) {
    TextureAtlas atlas = TextureAtlas::from_size(64, 32);
    atlas.add({ 8, 4, 16, 8 });

    const d1::Vec4 uv = atlas.uv_exact(0);
    CHECK_NEAR(uv.x, 8.0f / 64.0f, 1e-7f);
    CHECK_NEAR(uv.y, 4.0f / 32.0f, 1e-7f);
    CHECK_NEAR(uv.z, 24.0f / 64.0f, 1e-7f);
    CHECK_NEAR(uv.w, 12.0f / 32.0f, 1e-7f);
}

D1_TEST(an_atlas_with_no_size_cannot_divide_and_says_so_by_returning_everything) {
    TextureAtlas atlas = TextureAtlas::from_size(0, 0);
    atlas.add({ 0, 0, 8, 8 });

    const d1::Vec4 uv = atlas.uv(0);
    CHECK_EQ(uv.x, 0.0f);
    CHECK_EQ(uv.z, 1.0f);

    const d1::Vec4 exact = atlas.uv_exact(0);
    CHECK_EQ(exact.x, 0.0f);
    CHECK_EQ(exact.z, 1.0f);
}

D1_TEST(an_index_past_the_end_returns_the_whole_texture) {
    TextureAtlas atlas = TextureAtlas::from_grid(32, 32, 16, 16);
    REQUIRE_EQ(atlas.count(), 4);

    for (const int bad : { -1, 4, 99 }) {
        const d1::Vec4 uv = atlas.uv(bad);
        CHECK_EQ(uv.x, 0.0f);
        CHECK_EQ(uv.z, 1.0f);
    }
}

D1_TEST(from_texture_covers_everything_and_needs_no_inset) {
    // A sprite with a texture of its own, which is the case uv_exact() is for:
    // there is no neighbour to bleed in from, and insetting would throw away
    // half a texel of the image on each side.
    TextureAtlas atlas = TextureAtlas::from_size(16, 16);
    atlas.add({ 0, 0, 16, 16 });

    const d1::Vec4 exact = atlas.uv_exact(0);
    CHECK_EQ(exact.x, 0.0f);
    CHECK_EQ(exact.y, 0.0f);
    CHECK_EQ(exact.z, 1.0f);
    CHECK_EQ(exact.w, 1.0f);
}
