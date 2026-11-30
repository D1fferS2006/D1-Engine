// tests/render2d/glyph_atlas_test.cpp
//
// The packer, which is the part of the atlas with no OpenGL in it. GlyphAtlas
// itself owns a texture and is judged by looking at examples/12_text.
//
// The properties that matter are the two a packer can silently break: placed
// rectangles must never overlap, and none may leave the atlas. Both are
// checked by brute force over every pair, which is only affordable because the
// counts here are small — the proof harness did the same over 55,000
// placements before any of this was written.

#include "d1/core/random.h"
#include "d1/render2d/glyph_atlas.h"
#include "tests/test.h"

#include <vector>

using d1::render2d::PackedRect;
using d1::render2d::ShelfPacker;

namespace {

bool overlaps(const PackedRect& a, const PackedRect& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height
        && b.y < a.y + a.height;
}

bool inside(const PackedRect& r, int width, int height) {
    return r.x >= 0 && r.y >= 0 && r.x + r.width <= width && r.y + r.height <= height;
}

}  // namespace

D1_TEST(a_fresh_packer_places_its_first_rectangle_at_the_origin) {
    ShelfPacker packer;
    packer.reset(64, 64);
    CHECK_EQ(packer.shelf_count(), 0);
    CHECK_EQ(packer.used_height(), 0);

    PackedRect rect;
    REQUIRE(packer.place(10, 12, rect));
    CHECK_EQ(rect.x, 0);
    CHECK_EQ(rect.y, 0);
    CHECK_EQ(rect.width, 10);
    CHECK_EQ(rect.height, 12);

    // One shelf, as tall as what opened it.
    CHECK_EQ(packer.shelf_count(), 1);
    CHECK_EQ(packer.used_height(), 12);
}

D1_TEST(rectangles_fill_a_shelf_left_to_right) {
    ShelfPacker packer;
    packer.reset(64, 64);

    PackedRect first;
    PackedRect second;
    REQUIRE(packer.place(10, 8, first));
    REQUIRE(packer.place(15, 8, second));

    CHECK_EQ(second.x, 10);       // straight after the first
    CHECK_EQ(second.y, first.y);  // on the same shelf
    CHECK_EQ(packer.shelf_count(), 1);
}

D1_TEST(a_new_shelf_opens_below_the_last_when_the_row_is_full) {
    ShelfPacker packer;
    packer.reset(32, 64);

    PackedRect first;
    PackedRect second;
    REQUIRE(packer.place(20, 10, first));
    REQUIRE(packer.place(20, 10, second));   // 40 > 32, so it cannot share

    CHECK_EQ(second.x, 0);
    CHECK_EQ(second.y, 10);
    CHECK_EQ(packer.shelf_count(), 2);
    CHECK_EQ(packer.used_height(), 20);
}

D1_TEST(a_shorter_rectangle_reuses_a_taller_shelf) {
    // This is what makes shelf packing work at all for mixed sizes: a shelf
    // opened by a tall glyph still takes short ones.
    ShelfPacker packer;
    packer.reset(64, 64);

    PackedRect tall;
    PackedRect shorter;
    REQUIRE(packer.place(10, 20, tall));
    REQUIRE(packer.place(10, 6, shorter));

    CHECK_EQ(shorter.y, tall.y);         // same shelf
    CHECK_EQ(packer.shelf_count(), 1);
    CHECK_EQ(packer.used_height(), 20);  // and it did not grow
}

D1_TEST(a_taller_rectangle_will_not_squeeze_onto_a_short_shelf) {
    ShelfPacker packer;
    packer.reset(64, 64);

    PackedRect small;
    PackedRect tall;
    REQUIRE(packer.place(10, 6, small));
    REQUIRE(packer.place(10, 20, tall));

    CHECK_NE(tall.y, small.y);
    CHECK_EQ(packer.shelf_count(), 2);
}

D1_TEST(the_packer_refuses_what_cannot_fit_rather_than_overflowing) {
    ShelfPacker packer;
    packer.reset(16, 16);

    PackedRect rect;
    CHECK(!packer.place(20, 4, rect));    // wider than the atlas
    CHECK(!packer.place(4, 20, rect));    // taller than the atlas
    CHECK(!packer.place(20, 20, rect));

    // And a refusal must not have consumed anything on the way out.
    CHECK_EQ(packer.shelf_count(), 0);
    CHECK_EQ(packer.used_height(), 0);
    REQUIRE(packer.place(16, 16, rect));  // exactly filling it is fine
}

D1_TEST(a_zero_sized_rectangle_is_refused) {
    // Not an error case invented for the test: a space has an advance and no
    // bitmap at all, so the atlas asks for a zero-sized placement in the
    // ordinary course of laying out text. It must come back false so the
    // caller records the advance and allocates nothing.
    ShelfPacker packer;
    packer.reset(32, 32);

    PackedRect rect;
    CHECK(!packer.place(0, 10, rect));
    CHECK(!packer.place(10, 0, rect));
    CHECK(!packer.place(0, 0, rect));
    CHECK(!packer.place(-4, 10, rect));
    CHECK_EQ(packer.shelf_count(), 0);
}

D1_TEST(the_packer_fills_up_and_then_says_no) {
    ShelfPacker packer;
    packer.reset(32, 32);

    // Four shelves of 8, and then nothing more fits.
    PackedRect rect;
    for (int i = 0; i < 4; ++i) {
        REQUIRE(packer.place(32, 8, rect));
        CHECK_EQ(rect.y, i * 8);
    }
    CHECK_EQ(packer.used_height(), 32);
    CHECK(!packer.place(1, 1, rect));
}

D1_TEST(reset_forgets_everything) {
    ShelfPacker packer;
    packer.reset(32, 32);

    PackedRect rect;
    REQUIRE(packer.place(30, 30, rect));
    CHECK(!packer.place(30, 30, rect));

    packer.reset(32, 32);
    CHECK_EQ(packer.shelf_count(), 0);
    CHECK_EQ(packer.used_height(), 0);
    CHECK_EQ(packer.occupancy(), 0.0f);
    CHECK(packer.place(30, 30, rect));
}

D1_TEST(nothing_the_packer_places_ever_overlaps_or_escapes) {
    // The whole point of the thing, fuzzed. Glyph-shaped inputs: small, and
    // taller than wide about as often as not.
    d1::Random rng(5150);

    size_t previous = 0;
    for (const int size : { 64, 128, 256, 512 }) {
        ShelfPacker packer;
        packer.reset(size, size);

        std::vector<PackedRect> placed;
        for (int i = 0; i < 250; ++i) {
            // Drawn into named locals on purpose. Two calls to a stateful
            // random source inside one *argument list* are evaluated in
            // unspecified order, so GCC and Clang took the width and the
            // height in opposite orders and packed different rectangles —
            // which is how this test came to pass under one compiler and fail
            // under the other. A braced initialiser list would have been fine;
            // arguments are not. Found by the clang-debug preset, which is
            // what it is for.
            const int width  = rng.range_int(1, 40);
            const int height = rng.range_int(1, 48);

            PackedRect rect;
            if (!packer.place(width, height, rect)) continue;

            REQUIRE(inside(rect, size, size));
            for (const PackedRect& other : placed) REQUIRE(!overlaps(rect, other));
            placed.push_back(rect);
        }

        // Something has to have fitted, or the invariants above were checked
        // against an empty list and prove nothing. Stated as a property rather
        // than a threshold, because a threshold is a number somebody picked:
        // a bigger atlas must take at least as many rectangles as a smaller
        // one, and the largest must take most of what it was offered.
        CHECK_GT(placed.size(), size_t(4));
        CHECK_GE(placed.size(), previous);
        if (size == 512) CHECK_GT(placed.size(), size_t(200));
        previous = placed.size();
    }
}

D1_TEST(occupancy_counts_the_area_actually_placed) {
    ShelfPacker packer;
    packer.reset(100, 100);

    PackedRect rect;
    REQUIRE(packer.place(50, 50, rect));
    // A quarter of the atlas is inside a rectangle. What the *shelves* waste
    // is not counted, which is the point: this reports how much of the texture
    // holds something.
    CHECK_NEAR(packer.occupancy(), 0.25f, 0.0001f);

    REQUIRE(packer.place(50, 50, rect));
    CHECK_NEAR(packer.occupancy(), 0.5f, 0.0001f);
}

D1_TEST(occupancy_of_an_atlas_with_no_size_is_zero_rather_than_a_divide_by_zero) {
    ShelfPacker packer;
    packer.reset(0, 0);
    CHECK_EQ(packer.occupancy(), 0.0f);

    PackedRect rect;
    CHECK(!packer.place(1, 1, rect));
}
