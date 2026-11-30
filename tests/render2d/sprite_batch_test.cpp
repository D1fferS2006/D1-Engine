// tests/render2d/sprite_batch_test.cpp
//
// Everything the batcher *decides* is a free function over plain data, so all
// of it is checked here with no window: what order the sprites end up in,
// where the draw calls fall, and what four vertices a sprite becomes.
//
// What is not here is whether any of it appears on screen, which is judged by
// looking at examples/11_sprites. The split is deliberate and is the same one
// that keeps OpenGL out of gfx::Camera.
//
// A note on the texture pointers below: a default-constructed Texture2D makes
// no GL calls and holds id 0, so several of them can exist here with no
// context. The batcher only ever compares their addresses, which is exactly
// what a test needs.

#include "d1/gfx/texture.h"
#include "d1/render2d/sprite_batch.h"
#include "tests/test.h"

#include <cmath>
#include <cstdint>
#include <vector>

using d1::render2d::Sprite;
using d1::render2d::SpriteRun;
using d1::render2d::SpriteVertex;

namespace {

// Stand-ins for two different textures. Never bound, only compared.
d1::gfx::Texture2D texture_a;
d1::gfx::Texture2D texture_b;
d1::gfx::Texture2D texture_c;

Sprite at(int layer, const d1::gfx::Texture2D* texture, float x = 0.0f) {
    Sprite sprite;
    sprite.texture = texture;
    sprite.layer   = layer;
    sprite.centre  = { x, 0.0f };
    return sprite;
}

std::vector<SpriteRun> runs_of(const std::vector<Sprite>& sprites) {
    std::vector<SpriteRun> runs;
    d1::render2d::find_runs(sprites, runs);
    return runs;
}

}  // namespace

// ----------------------------------------------------------------- the sort

D1_TEST(the_sort_puts_lower_layers_first) {
    std::vector<Sprite> sprites{ at(5, &texture_a), at(-2, &texture_a), at(0, &texture_a) };
    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(3));
    CHECK_EQ(sprites[0].layer, -2);
    CHECK_EQ(sprites[1].layer, 0);
    CHECK_EQ(sprites[2].layer, 5);
}

D1_TEST(the_sort_is_stable_within_a_layer) {
    // This is the rule the whole ordering rests on: two sprites on one layer
    // keep the order they were queued in, so "drawn later is on top" holds.
    // Break it and overlapping sprites of the same layer flicker between
    // frames, which is the most confusing possible symptom.
    std::vector<Sprite> sprites;
    for (int i = 0; i < 8; ++i) {
        sprites.push_back(at(i % 2 == 0 ? 1 : 0, &texture_a, float(i)));
    }
    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(8));
    // Layer 0 took the odd submissions, in submission order: 1, 3, 5, 7.
    CHECK_EQ(sprites[0].centre.x, 1.0f);
    CHECK_EQ(sprites[1].centre.x, 3.0f);
    CHECK_EQ(sprites[2].centre.x, 5.0f);
    CHECK_EQ(sprites[3].centre.x, 7.0f);
    // Then layer 1 took the even ones, also in order.
    CHECK_EQ(sprites[4].centre.x, 0.0f);
    CHECK_EQ(sprites[5].centre.x, 2.0f);
    CHECK_EQ(sprites[6].centre.x, 4.0f);
    CHECK_EQ(sprites[7].centre.x, 6.0f);
}

D1_TEST(the_sort_leaves_an_already_ordered_frame_exactly_as_it_was) {
    std::vector<Sprite> sprites{ at(0, &texture_a, 1.0f), at(0, &texture_a, 2.0f),
                                 at(1, &texture_a, 3.0f), at(2, &texture_a, 4.0f) };
    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(4));
    CHECK_EQ(sprites[0].centre.x, 1.0f);
    CHECK_EQ(sprites[1].centre.x, 2.0f);
    CHECK_EQ(sprites[2].centre.x, 3.0f);
    CHECK_EQ(sprites[3].centre.x, 4.0f);
}

D1_TEST(the_sort_handles_the_ends_of_the_layer_range) {
    std::vector<Sprite> sprites{ at(d1::render2d::max_layer, &texture_a, 3.0f),
                                 at(0, &texture_a, 2.0f),
                                 at(d1::render2d::min_layer, &texture_a, 1.0f) };
    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(3));
    CHECK_EQ(sprites[0].centre.x, 1.0f);
    CHECK_EQ(sprites[1].centre.x, 2.0f);
    CHECK_EQ(sprites[2].centre.x, 3.0f);
}

D1_TEST(a_layer_outside_the_range_is_clamped_rather_than_dropped) {
    // Clamping is a choice: a sprite in the wrong layer is visible and
    // therefore fixable, where a dropped sprite looks like a bug somewhere
    // else entirely and an assert would take the whole program with it. What
    // must not happen is indexing a bucket that does not exist, which is what
    // this really guards.
    std::vector<Sprite> sprites{ at(1'000'000, &texture_a, 2.0f),
                                 at(-1'000'000, &texture_a, 1.0f),
                                 at(0, &texture_a, 1.5f) };
    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(3));
    CHECK_EQ(sprites[0].centre.x, 1.0f);    // clamped to min_layer
    CHECK_EQ(sprites[1].centre.x, 1.5f);
    CHECK_EQ(sprites[2].centre.x, 2.0f);    // clamped to max_layer
}

D1_TEST(two_sprites_are_enough_to_need_sorting) {
    // The smallest frame that can be in the wrong order, and a gap the tests
    // had: mutation testing raised the "nothing to do" threshold from two to
    // three and every other test stayed green, because nothing else sorted
    // exactly two sprites. A two-sprite frame is not a corner case either — it
    // is a game with two sprites in it.
    std::vector<Sprite> sprites{ at(3, &texture_a, 2.0f), at(1, &texture_a, 1.0f) };
    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(2));
    CHECK_EQ(sprites[0].centre.x, 1.0f);
    CHECK_EQ(sprites[1].centre.x, 2.0f);
}

D1_TEST(the_sort_copes_with_nothing_and_with_one) {
    std::vector<Sprite> scratch;

    std::vector<Sprite> none;
    d1::render2d::sort_by_layer(none, scratch);
    CHECK(none.empty());

    std::vector<Sprite> one{ at(7, &texture_a, 1.0f) };
    d1::render2d::sort_by_layer(one, scratch);
    REQUIRE_EQ(one.size(), size_t(1));
    CHECK_EQ(one[0].centre.x, 1.0f);
}

D1_TEST(the_sort_moves_every_sprite_and_invents_none) {
    // A counting sort writes each element to an offset it works out itself, so
    // an off-by-one in the prefix sum would drop one sprite and duplicate
    // another while leaving the count right. Checked by tallying layers.
    std::vector<Sprite> sprites;
    for (int i = 0; i < 100; ++i) sprites.push_back(at(i % 7, &texture_a, float(i)));

    std::vector<Sprite> scratch;
    d1::render2d::sort_by_layer(sprites, scratch);

    REQUIRE_EQ(sprites.size(), size_t(100));
    std::vector<int> seen(100, 0);
    for (const Sprite& sprite : sprites) {
        const int which = static_cast<int>(sprite.centre.x);
        REQUIRE(which >= 0 && which < 100);
        ++seen[static_cast<size_t>(which)];
    }
    for (int i = 0; i < 100; ++i) CHECK_EQ(seen[static_cast<size_t>(i)], 1);
}

// ----------------------------------------------------------------- the runs

D1_TEST(neighbours_sharing_a_texture_become_one_run) {
    const std::vector<Sprite> sprites{ at(0, &texture_a), at(0, &texture_a),
                                       at(0, &texture_a) };
    const std::vector<SpriteRun> runs = runs_of(sprites);

    REQUIRE_EQ(runs.size(), size_t(1));
    CHECK_EQ(runs[0].first, size_t(0));
    CHECK_EQ(runs[0].count, size_t(3));
    CHECK(runs[0].texture == &texture_a);
}

D1_TEST(a_texture_change_is_a_new_draw_call) {
    const std::vector<Sprite> sprites{ at(0, &texture_a), at(0, &texture_b),
                                       at(0, &texture_b), at(0, &texture_c) };
    const std::vector<SpriteRun> runs = runs_of(sprites);

    REQUIRE_EQ(runs.size(), size_t(3));
    CHECK_EQ(runs[0].count, size_t(1));
    CHECK_EQ(runs[1].count, size_t(2));
    CHECK_EQ(runs[1].first, size_t(1));
    CHECK_EQ(runs[2].first, size_t(3));
}

D1_TEST(the_same_texture_returning_later_does_not_rejoin_the_earlier_run) {
    // A B A is three calls, not two. Merging the two A sprites would move the
    // B sprite relative to them, which with alpha blending is a different
    // picture — the whole reason nothing here is reordered to make runs
    // longer.
    const std::vector<Sprite> sprites{ at(0, &texture_a), at(0, &texture_b),
                                       at(0, &texture_a) };
    const std::vector<SpriteRun> runs = runs_of(sprites);

    REQUIRE_EQ(runs.size(), size_t(3));
    CHECK(runs[0].texture == &texture_a);
    CHECK(runs[1].texture == &texture_b);
    CHECK(runs[2].texture == &texture_a);
}

D1_TEST(a_sprite_with_no_texture_is_skipped_and_ends_the_run) {
    // The vertices for the sprites either side of it are no longer adjacent in
    // the buffer, so one run cannot span the hole. SpriteBatch::draw() refuses
    // these before they get here, which is why this costs nothing in practice.
    std::vector<Sprite> sprites{ at(0, &texture_a), at(0, nullptr), at(0, &texture_a) };
    const std::vector<SpriteRun> runs = runs_of(sprites);

    REQUIRE_EQ(runs.size(), size_t(2));
    CHECK_EQ(runs[0].first, size_t(0));
    CHECK_EQ(runs[0].count, size_t(1));
    CHECK_EQ(runs[1].first, size_t(2));
    CHECK_EQ(runs[1].count, size_t(1));
}

D1_TEST(runs_of_nothing_and_of_nothing_drawable) {
    CHECK(runs_of({}).empty());

    const std::vector<Sprite> invisible{ at(0, nullptr), at(0, nullptr) };
    CHECK(runs_of(invisible).empty());
}

D1_TEST(the_runs_account_for_every_drawable_sprite_exactly_once) {
    // The batcher builds vertices by walking the runs and trusts their counts
    // to add up to what it allocated, so a run that overlapped or skipped a
    // sprite would read or write the wrong part of the buffer.
    std::vector<Sprite> sprites;
    const d1::gfx::Texture2D* wheel[3] = { &texture_a, &texture_b, &texture_c };
    for (int i = 0; i < 30; ++i) sprites.push_back(at(0, wheel[(i / 4) % 3], float(i)));

    const std::vector<SpriteRun> runs = runs_of(sprites);

    size_t total = 0;
    size_t next  = 0;
    for (const SpriteRun& run : runs) {
        CHECK_EQ(run.first, next);      // contiguous, in order
        next = run.first + run.count;
        total += run.count;
    }
    CHECK_EQ(total, sprites.size());
    CHECK_EQ(next, sprites.size());
}

// -------------------------------------------------------------- the corners

D1_TEST(an_unrotated_quad_is_centred_on_its_centre) {
    Sprite sprite;
    sprite.texture = &texture_a;
    sprite.centre  = { 100.0f, 50.0f };
    sprite.size    = { 20.0f, 10.0f };

    SpriteVertex quad[4];
    d1::render2d::write_quad(sprite, quad);

    // Top-left, top-right, bottom-right, bottom-left. "Top" is the smaller y,
    // which is up on screen under ortho_2d().
    CHECK_EQ(quad[0].position.x, 90.0f);
    CHECK_EQ(quad[0].position.y, 45.0f);
    CHECK_EQ(quad[1].position.x, 110.0f);
    CHECK_EQ(quad[1].position.y, 45.0f);
    CHECK_EQ(quad[2].position.x, 110.0f);
    CHECK_EQ(quad[2].position.y, 55.0f);
    CHECK_EQ(quad[3].position.x, 90.0f);
    CHECK_EQ(quad[3].position.y, 55.0f);
}

D1_TEST(the_uv_rect_maps_corner_for_corner) {
    Sprite sprite;
    sprite.texture = &texture_a;
    sprite.uv_rect = { 0.25f, 0.5f, 0.75f, 1.0f };

    SpriteVertex quad[4];
    d1::render2d::write_quad(sprite, quad);

    // The top-left corner takes the top-left of the region, which is what
    // makes a sheet come out the right way up.
    CHECK_EQ(quad[0].uv.x, 0.25f);
    CHECK_EQ(quad[0].uv.y, 0.5f);
    CHECK_EQ(quad[1].uv.x, 0.75f);
    CHECK_EQ(quad[1].uv.y, 0.5f);
    CHECK_EQ(quad[2].uv.x, 0.75f);
    CHECK_EQ(quad[2].uv.y, 1.0f);
    CHECK_EQ(quad[3].uv.x, 0.25f);
    CHECK_EQ(quad[3].uv.y, 1.0f);
}

D1_TEST(flipping_swaps_the_texture_and_leaves_the_quad_where_it_was) {
    // A character turning around must not also move, which is why flipping is
    // a uv swap rather than a negative size.
    Sprite sprite;
    sprite.texture = &texture_a;
    sprite.centre  = { 10.0f, 20.0f };
    sprite.size    = { 4.0f, 6.0f };
    sprite.uv_rect = { 0.0f, 0.0f, 0.5f, 0.25f };

    SpriteVertex plain[4];
    d1::render2d::write_quad(sprite, plain);

    sprite.flip_x = true;
    SpriteVertex flipped[4];
    d1::render2d::write_quad(sprite, flipped);

    for (int corner = 0; corner < 4; ++corner) {
        CHECK_EQ(flipped[corner].position.x, plain[corner].position.x);
        CHECK_EQ(flipped[corner].position.y, plain[corner].position.y);
    }
    CHECK_EQ(flipped[0].uv.x, 0.5f);
    CHECK_EQ(flipped[1].uv.x, 0.0f);
    CHECK_EQ(flipped[0].uv.y, plain[0].uv.y);   // vertically untouched

    sprite.flip_x = false;
    sprite.flip_y = true;
    SpriteVertex upside_down[4];
    d1::render2d::write_quad(sprite, upside_down);
    CHECK_EQ(upside_down[0].uv.y, 0.25f);
    CHECK_EQ(upside_down[3].uv.y, 0.0f);
    CHECK_EQ(upside_down[0].uv.x, plain[0].uv.x);
}

D1_TEST(rotating_a_quad_turns_it_about_its_centre) {
    Sprite sprite;
    sprite.texture  = &texture_a;
    sprite.centre   = { 0.0f, 0.0f };
    sprite.size     = { 2.0f, 2.0f };
    sprite.rotation = d1::half_pi;   // a quarter turn, +x toward +y

    SpriteVertex quad[4];
    d1::render2d::write_quad(sprite, quad);

    // The corner that was at (-1, -1) turns to (1, -1): x' = x*cos - y*sin
    // with cos 0 and sin 1 gives (0 - -1, -1 + 0).
    CHECK_NEAR(quad[0].position.x, 1.0f, 1e-6f);
    CHECK_NEAR(quad[0].position.y, -1.0f, 1e-6f);
    CHECK_NEAR(quad[1].position.x, 1.0f, 1e-6f);
    CHECK_NEAR(quad[1].position.y, 1.0f, 1e-6f);
    CHECK_NEAR(quad[2].position.x, -1.0f, 1e-6f);
    CHECK_NEAR(quad[2].position.y, 1.0f, 1e-6f);

    // The centre is unmoved, which is what "about its centre" means: the four
    // corners still average to it.
    float sum_x = 0.0f;
    float sum_y = 0.0f;
    for (const SpriteVertex& vertex : quad) {
        sum_x += vertex.position.x;
        sum_y += vertex.position.y;
    }
    CHECK_NEAR(sum_x / 4.0f, 0.0f, 1e-6f);
    CHECK_NEAR(sum_y / 4.0f, 0.0f, 1e-6f);
}

D1_TEST(a_full_turn_comes_back_to_where_it_started) {
    // The fast path for rotation zero must agree with the general path, or a
    // sprite would jump the moment it started turning. A full turn is the one
    // angle where the two must produce the same answer.
    Sprite sprite;
    sprite.texture = &texture_a;
    sprite.centre  = { 7.0f, -3.0f };
    sprite.size    = { 5.0f, 2.0f };

    SpriteVertex unrotated[4];
    d1::render2d::write_quad(sprite, unrotated);

    sprite.rotation = d1::tau;
    SpriteVertex turned[4];
    d1::render2d::write_quad(sprite, turned);

    for (int corner = 0; corner < 4; ++corner) {
        CHECK_NEAR(turned[corner].position.x, unrotated[corner].position.x, 1e-4f);
        CHECK_NEAR(turned[corner].position.y, unrotated[corner].position.y, 1e-4f);
    }
}

D1_TEST(rotation_turns_positive_x_toward_positive_y) {
    // Which way round it goes is a convention, and an unpinned convention
    // reverses itself the first time somebody tidies the maths.
    //
    // Stated on the quad's right-hand edge rather than on a corner, because a
    // corner starts off the axis and moves in both x and y — which is what
    // made the first version of this test assert the wrong sign and fail. The
    // midpoint of the right edge is the +x axis exactly, so where it goes is
    // the convention with nothing else mixed in.
    Sprite sprite;
    sprite.texture  = &texture_a;
    sprite.centre   = { 0.0f, 0.0f };
    sprite.size     = { 2.0f, 2.0f };
    sprite.rotation = 0.1f;

    SpriteVertex quad[4];
    d1::render2d::write_quad(sprite, quad);

    // Corners 1 and 2 are the top-right and bottom-right, so their midpoint is
    // where (half_width, 0) ended up.
    const float right_x = (quad[1].position.x + quad[2].position.x) * 0.5f;
    const float right_y = (quad[1].position.y + quad[2].position.y) * 0.5f;

    CHECK_NEAR(right_x, std::cos(0.1f), 1e-6f);
    CHECK_NEAR(right_y, std::sin(0.1f), 1e-6f);
    CHECK_GT(right_y, 0.0f);   // the convention: +x moved toward +y
}

// -------------------------------------------------------------- the packing

D1_TEST(colours_pack_to_bytes_in_red_green_blue_alpha_order) {
    // The shader reads these back as a UByte4Norm vec4, so the byte order is a
    // contract with the vertex layout. Getting it wrong swaps red and blue,
    // which looks like a shader bug.
    CHECK_EQ(d1::render2d::pack_colour({ 1.0f, 0.0f, 0.0f, 1.0f }), std::uint32_t(0xff0000ff));
    CHECK_EQ(d1::render2d::pack_colour({ 0.0f, 1.0f, 0.0f, 1.0f }), std::uint32_t(0xff00ff00));
    CHECK_EQ(d1::render2d::pack_colour({ 0.0f, 0.0f, 1.0f, 1.0f }), std::uint32_t(0xffff0000));
    CHECK_EQ(d1::render2d::pack_colour({ 1.0f, 1.0f, 1.0f, 1.0f }), std::uint32_t(0xffffffff));
    CHECK_EQ(d1::render2d::pack_colour({ 0.0f, 0.0f, 0.0f, 0.0f }), std::uint32_t(0x00000000));
}

D1_TEST(packing_rounds_rather_than_truncates) {
    // 0.5 * 255 is 127.5. Truncating makes mid grey darker than half of white,
    // which is invisible one sprite at a time and obvious in a gradient.
    const std::uint32_t grey = d1::render2d::pack_colour({ 0.5f, 0.5f, 0.5f, 1.0f });
    CHECK_EQ(grey & 0xffu, std::uint32_t(128));
}

D1_TEST(packing_clamps_rather_than_wrapping) {
    // An over-bright colour is an easy thing for a game to compute, and
    // wrapping would turn "twice as bright" into black.
    CHECK_EQ(d1::render2d::pack_colour({ 2.0f, 2.0f, 2.0f, 2.0f }), std::uint32_t(0xffffffff));
    CHECK_EQ(d1::render2d::pack_colour({ -1.0f, -1.0f, -1.0f, -1.0f }), std::uint32_t(0x00000000));
}

// -------------------------------------------------------------- the indices

D1_TEST(the_index_pattern_makes_two_triangles_sharing_a_diagonal) {
    std::uint32_t pattern[6];
    d1::render2d::write_quad_indices(0, pattern);

    // 0,1,2 then 2,3,0: the two corners of the diagonal appear in both
    // triangles, which is what lets four vertices draw six corners.
    const std::uint32_t want[6] = { 0, 1, 2, 2, 3, 0 };
    for (int i = 0; i < 6; ++i) CHECK_EQ(pattern[i], want[static_cast<size_t>(i)]);
}

D1_TEST(the_index_pattern_is_relative_to_the_quads_first_vertex) {
    // Quad 3 owns vertices 12..15. If this did not offset, every quad after
    // the first would draw the first quad's corners.
    std::uint32_t pattern[6];
    d1::render2d::write_quad_indices(12, pattern);

    const std::uint32_t want[6] = { 12, 13, 14, 14, 15, 12 };
    for (int i = 0; i < 6; ++i) CHECK_EQ(pattern[i], want[static_cast<size_t>(i)]);
}
