// d1/render2d/tilemap.h
//
// What it does: stores a grid of tiles in layers, works out which of them the
// camera can see, and hands those to the sprite batch.
//
// Why it exists: this is the first step that mostly *uses* what is already
// here rather than adding something new. The tiles live in a
// [TextureAtlas](texture_atlas.h), they are drawn by a
// [SpriteBatch](sprite_batch.h), and the animated ones are driven by
// [anim/Animator2D](../anim/animator2d.h). What a tilemap adds is the two
// things none of those can do: somewhere to put a hundred thousand tile ids,
// and a way to not look at ninety-nine thousand of them every frame.
//
// **Culling is the whole point, and it is arithmetic rather than a search.**
// Tiles sit on a lattice, so "which tiles does this rectangle touch" is four
// divisions — there is nothing to search. Measured on this machine, one dense
// layer and a 1280x720 view at 32 pixels a tile:
//
//     map          the whole map      culled
//     2048x2048         325.72 ms   0.0137 ms      23,800x
//     8192x8192        7273.47 ms   0.0120 ms     605,000x
//
// A 2048-square map drawn without culling costs twenty frames to draw one
// frame. That is why `draw()` takes a view rectangle and there is no version
// of it that does not.
//
// **`world/spatial.h` has nothing to offer here**, which is worth saying
// because it is the obvious thing to reach for. The hash grid is for objects at
// arbitrary positions, where finding the ones near a point genuinely is a
// search. Tiles are already on a grid; asking a second grid where the first
// grid's cells are would be slower than dividing by the tile size.
//
// ---------------------------------------------------------------------------
// **One flat vector per layer, and no chunks.** The textbook answer is to chop
// the map into chunks. It was measured first, at four sizes, dense and sparse,
// the same way step 10b's benchmark cancelled the octree. One layer, the same
// 40x23 tile view, microseconds per frame:
//
//     map          dense flat  dense chunked     sparse flat  sparse chunked
//     128x128         2.32 us        2.36 us         0.50 us         0.03 us
//     512x512         2.41 us        2.39 us         0.70 us         0.15 us
//     2048x2048       3.91 us        2.86 us         2.10 us         0.16 us
//     8192x8192       4.83 us        3.33 us         3.22 us         0.18 us
//
// A frame at 60 Hz is 16,666 us. The largest gap in that table is 3 us, or
// 0.02% of a frame, for a layer of indirection on every single tile lookup and
// a chunk allocator. Chunks also make editing *slower* — a million random
// `set_tile` calls cost 69 ms flat against 122 ms chunked, because a chunk that
// does not exist yet has to be made.
//
// Where chunks genuinely win is **memory on a large, mostly empty map**. A flat
// layer costs 4 bytes per cell whether or not anything is in it:
//
//     8192x8192, one chunk in twenty used:   flat 256.0 MB   chunked 13.7 MB
//
// So the rule this file is built on: **flat up to a few thousand tiles square,
// and chunks when a map is both huge and mostly empty.** 2048-square is 16 MB a
// layer and fine; 8192-square is 256 MB and is not. If that day comes, the case
// has to beat the numbers above rather than start from scratch — same rule as
// the octree and the persistently mapped vertex ring.
// ---------------------------------------------------------------------------
//
// How to use it:
//
//     Tilemap map;
//     map.create(64, 48, { 32.0f, 32.0f });      // 64x48 cells, 32 units each
//     const int ground = map.add_layer("ground", 0);
//     const int trees  = map.add_layer("trees", 1);
//     map.set_tile(ground, 3, 5, 12);            // tile id 12 at cell (3, 5)
//
//     // ... each frame, with the rectangle the camera can see:
//     map.draw(batch, tileset, view_min, view_max);
//     batch.flush(ortho_2d(width, height));
//
// **Cell (0, 0) is at `origin`, x grows right and y grows down** — the same
// direction as `TextureAtlas` regions and `ortho_2d()`, so a map written out as
// rows of text in a source file appears the way it is written. Nothing here
// cares which way up the camera is; a y-up camera draws row 0 at the bottom
// and every line of this file still holds.
//
// **A tile id is not necessarily an atlas index.** `tile_frame()` maps one to
// the other, and it exists for exactly one reason: animated tiles. Water is one
// id in the map and four cells in the sheet, and re-writing every water cell
// four times a second would be absurd. So the game drives an `Animator2D` and
// assigns its answer to the id:
//
//     water.update(dt);
//     map.set_tile_frame(water_id, water.frame());   // every water cell, at once
//
// That one line is also why this file includes nothing from `anim/`. `render2d`
// and `anim` are siblings in [rule 1](../../README.md#six-architectural-rules)
// and neither may include the other, so the tilemap holds a number and the game
// decides what puts it there — a clock, a script, or a player pulling a lever.
//
// **Autotiling is computed while drawing, not stored.** A cell can be drawn
// from *which of its neighbours match it* rather than from what was put there,
// so a line of dirt laid down with one id grows its own corners and edges. The
// alternative is to bake the answer into a byte per cell and keep it true as
// the map is edited; that was measured first:
//
//     drawing, mask computed each frame      12.10 us
//     drawing, answer stored per cell         4.79 us
//     a million edits, plain                    34 ms
//     a million edits, keeping it true         467 ms
//
// Storing it saves 7 us on a 16,666 us frame — 0.04% — and costs **14x the
// edit time**, four megabytes on a 2048-square map, and an invalidation
// protocol that can be wrong. So the mask is built in the draw loop, where it
// cannot go stale.
//
// **Solid tiles are stored and never queried.** `set_solid()` records which ids
// are walls, because a map rebuilt later to add a flag is a map rebuilt, and
// the flag costs one byte per tile *type*. What is deliberately not here is any
// use of it: no sweeps, no raycasts, no "move this box until it hits
// something". Those belong to the solver in Phase 5, and inventing their
// interface before the solver exists would mean writing it twice.

#pragma once

#include "d1/math/vec.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/texture_atlas.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d1::render2d {

// A cell with nothing in it. Any negative id draws nothing, so a map can use
// -1 everywhere and a game that arrives at some other negative number by
// accident gets a hole rather than a wrong tile.
inline constexpr int empty_tile = -1;

// The largest tile id that may carry properties. A tileset is a sheet of
// pictures; one with more than this many distinct tiles is a mistake, and
// without a limit a stray id would ask for an allocation the size of a disk.
inline constexpr int max_tile_types = 65536;

// How far from the origin a tile coordinate may be. Beyond 2^24 a float can no
// longer name individual integers, so a position out there cannot pick a tile
// anyway — and the cast that turns a position into a coordinate is undefined
// behaviour for anything a float can hold and an int cannot, which is what
// `-fsanitize=float-cast-overflow` exists to catch.
inline constexpr int tile_coord_limit = 1 << 24;

// Which of the eight neighbours match, as bits. The layout, which every
// autotile sheet below is numbered against:
//
//     NW  N  NE        1    2    4
//      W  .   E        8         16
//     SW  S  SE       32   64   128
inline constexpr std::uint8_t neighbour_nw = 1;
inline constexpr std::uint8_t neighbour_n  = 2;
inline constexpr std::uint8_t neighbour_ne = 4;
inline constexpr std::uint8_t neighbour_w  = 8;
inline constexpr std::uint8_t neighbour_e  = 16;
inline constexpr std::uint8_t neighbour_sw = 32;
inline constexpr std::uint8_t neighbour_s  = 64;
inline constexpr std::uint8_t neighbour_se = 128;

// How many neighbours a tile looks at, and therefore how many tiles its sheet
// needs. Both are supported because the difference is two lookup tables rather
// than two designs — what they really cost is *art*, sixteen drawings against
// forty-seven.
enum class AutotileScheme {
    // The four edge neighbours. Sixteen tiles, and the four bits are the index
    // directly. Enough for paths, platforms and pipes.
    Edges,

    // All eight. 256 arrangements, which collapse to **47** distinct tiles
    // because a corner cannot be seen unless both of its edges are filled.
    // What walls and terrain need to look right.
    Corners,
};

inline constexpr int autotile_edge_tiles   = 16;
inline constexpr int autotile_corner_tiles = 47;

// How many tiles a scheme's sheet holds.
int autotile_tile_count(AutotileScheme scheme);

// A corner only means anything when both of its edges are there: with N unset,
// whether NW is filled cannot change the picture, because the tile already has
// an open edge along the top and the corner is behind it. Culling those is the
// entire reason 256 arrangements are 47 tiles, and it is **idempotent** — a
// culled mask is its own answer.
std::uint8_t autotile_cull_corners(std::uint8_t mask);

// Which tile of the scheme's sheet a neighbourhood draws. `Edges` ignores the
// corner bits and packs N, E, S, W into 0..15; `Corners` culls and then looks
// up 0..46. The 47 are numbered by ascending mask, which is an arbitrary order
// and therefore one a sheet has to be drawn against — `autotile_mask_for()` is
// the inverse, and is what a sheet generator or an editor wants.
int autotile_index(std::uint8_t mask, AutotileScheme scheme);

// The arrangement a tile index means: the inverse of `autotile_index()`. Out of
// range answers 0, which is the tile with no neighbours at all.
std::uint8_t autotile_mask_for(int index, AutotileScheme scheme);

// One cell, as a pair of whole numbers. May be outside the map: ask
// `in_bounds()` before using it.
struct TileCoord {
    int x = 0;
    int y = 0;
};

// A rectangle of cells, **half open** — x0 up to but not including x1, which is
// what makes `for (int x = r.x0; x < r.x1; ++x)` the loop and makes an empty
// range spell itself.
struct TileRange {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;

    int  width() const { return x1 - x0; }
    int  height() const { return y1 - y0; }
    int  count() const { return empty() ? 0 : width() * height(); }
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    bool contains(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// How an autotiled id picks its picture.
struct Autotile {
    // Where the run of 16 or 47 tiles starts in the atlas. The tile drawn is
    // this plus `autotile_index()`, so the sheet has to be laid out in the
    // order `autotile_mask_for()` describes.
    int first_frame = 0;

    AutotileScheme scheme = AutotileScheme::Edges;

    // Whether a neighbour off the edge of the map counts as matching. **True
    // by default**, which draws a map that continues past what is loaded — the
    // usual case for a scrolling level. False draws a border all round the
    // map, which is what a single-screen level wants.
    bool outside_matches = true;
};

// What a tile id means, as opposed to where it is. One of these per *type* of
// tile, not per cell — a thousand grass cells share one entry.
struct TileInfo {
    // Which atlas cell this id draws as. Defaults to the id itself, so a map
    // whose ids are already sheet indices — which is most of them — never
    // touches this. Animation is what moves it: see `set_tile_frame()`.
    int frame = 0;

    // Which ids this one counts as the same as, for autotiling. Defaults to
    // the id itself, so every tile is its own terrain until told otherwise.
    // Giving three grass ids one group makes a path drawn through them join up
    // across all three.
    int group = 0;

    // Whether this tile is a wall. Stored for the Phase 5 solver and used by
    // nothing here; see the note at the top.
    bool solid = false;

    // Whether `autotile` below means anything. Separate from the struct rather
    // than a sentinel inside it, because 0 is a perfectly good `first_frame`.
    bool autotiled = false;

    Autotile autotile;
};

// One layer of the map: a full grid of ids, and how to draw them.
struct TileLayer {
    std::string name;

    // Goes straight into `Sprite::layer`, so it decides what draws over what,
    // across the whole frame rather than just within the map. Two tilemap
    // layers and the player can interleave.
    int sort_layer = 0;

    // Multiplied into every tile of this layer. What fades a roof out when the
    // player walks under it, and what tints a background layer into the
    // distance.
    Vec4 tint{ 1.0f, 1.0f, 1.0f, 1.0f };

    bool visible = true;

    // width * height ids, row-major: index y * width + x. Public because
    // loading a map from a file is a bulk write and there is no reason to make
    // it go one cell at a time.
    std::vector<int> tiles;
};

// ---------------------------------------------------------------------------
// The decisions, as plain functions. No map, no layers, no OpenGL — this is the
// arithmetic, and it is tested directly.

// Which cell contains a world position. May be outside the map, which is a
// meaningful answer: "the cursor is two cells left of the map". A position that
// is NaN or infinite answers with a coordinate far outside any possible map, so
// `Tilemap::in_bounds()` says no rather than the cast being undefined.
TileCoord tile_containing(Vec2 origin, Vec2 tile_size, Vec2 world);

// Which cells a rectangle touches, clamped to a map of `width` x `height`.
//
// **It culls generously: never tight, never short.** Two routes through float
// do not agree on a boundary — an edge placed exactly on cell k's edge by a
// multiply divides back to something other than k 35% of the time — so a range
// that is exactly right is not a thing this can be. Measured against a
// per-tile overlap test over 400,000 random cases, a quarter of them with an
// edge deliberately on a boundary: it is **never more than one cell larger per
// side** than the true range, and the most of a cell it ever leaves out is
// **1.4e-5 of one**, which is four ten-thousandths of a pixel at 32 pixels a
// tile. A cell left out is a hole at the edge of the screen; a cell too many is
// one more sprite in a batch that was already cheap. Those are not the same
// mistake, and this makes the harmless one.
//
// A game whose tiles are *drawn* larger than their cell — a tree in a
// one-cell slot — wants a margin, and does not need one here: pass a bigger
// rectangle. `tile_range(o, s, w, h, view_min - s, view_max + s)` is one cell
// of margin all round.
TileRange tile_range(Vec2 origin, Vec2 tile_size, int width, int height, Vec2 view_min,
                     Vec2 view_max);

// ---------------------------------------------------------------------------

class Tilemap {
public:
    Tilemap() = default;

    // Lays out an empty map. Every cell starts as `empty_tile` and there are no
    // layers yet. A size or a tile size that is not positive makes an empty map
    // and says so in the log, rather than dividing by zero later.
    void create(int width, int height, Vec2 tile_size, Vec2 origin = { 0.0f, 0.0f });

    bool ok() const { return width_ > 0 && height_ > 0; }

    int  width() const { return width_; }
    int  height() const { return height_; }
    Vec2 tile_size() const { return tile_size_; }
    Vec2 origin() const { return origin_; }

    // Where the map's far corner is, so a camera can be stopped at the edge.
    Vec2 world_size() const {
        return { tile_size_.x * float(width_), tile_size_.y * float(height_) };
    }

    // Moves the whole map without touching a cell.
    void set_origin(Vec2 origin) { origin_ = origin; }

    // ----------------------------------------------------------------- layers

    // Appends a layer of empty cells and returns its index. Layers draw in
    // `sort_layer` order, not in the order they were added.
    int add_layer(std::string_view name = "", int sort_layer = 0);

    int layer_count() const { return static_cast<int>(layers_.size()); }

    // Every one of these ignores an index that is not a layer, and the readers
    // answer with the default — the same forgiveness as `TextureAtlas::region`,
    // and for the same reason: a wrong index should be visible on screen, not a
    // crash.
    void             set_layer_visible(int layer, bool visible);
    bool             layer_visible(int layer) const;
    void             set_layer_tint(int layer, Vec4 tint);
    Vec4             layer_tint(int layer) const;
    void             set_layer_sort(int layer, int sort_layer);
    int              layer_sort(int layer) const;
    std::string_view layer_name(int layer) const;

    // The raw ids, row-major, for loading and saving. Empty for a bad index.
    std::span<const int> layer_tiles(int layer) const;

    // Replaces a whole layer at once. `tiles` must hold width * height ids;
    // anything else is refused and logged, because a half-written layer is
    // worse than an unwritten one.
    bool set_layer_tiles(int layer, std::span<const int> tiles);

    // ------------------------------------------------------------------ cells

    bool in_bounds(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    // `empty_tile` for a cell outside the map or a layer that is not one, so a
    // game may walk off the edge without checking first.
    int tile(int layer, int x, int y) const;

    // Ignored outside the map, for the same reason.
    void set_tile(int layer, int x, int y, int id);

    // Fills a rectangle of cells, clipped to the map.
    void fill(int layer, TileRange range, int id);

    // Every cell of a layer back to `empty_tile`.
    void clear_layer(int layer);

    // ---------------------------------------------------------------- tileset

    // What id draws as. The point of it is animation — one assignment moves
    // every cell holding that id, at once:
    //
    //     map.set_tile_frame(water_id, water_animator.frame());
    //
    // An id with nothing set draws as itself.
    void set_tile_frame(int id, int atlas_index);
    int  tile_frame(int id) const;

    // Which ids count as the same terrain when autotiling. An id with nothing
    // set is its own group, so this only has to be called where several ids
    // should join up.
    void set_tile_group(int id, int group);
    int  tile_group(int id) const;

    // Makes an id autotile: it then draws from its neighbours rather than from
    // `tile_frame()`, and the two are mutually exclusive — `set_tile_frame()`
    // on an autotiled id changes a number nothing reads.
    void            set_autotile(int id, const Autotile& autotile);
    void            clear_autotile(int id);
    const Autotile* autotile(int id) const;   // null when the id is not autotiled

    // Marks a tile *type* as a wall. Stored for Phase 5's solver; see the note
    // at the top of this file for why nothing here reads it.
    void set_solid(int id, bool is_solid);
    bool solid(int id) const;

    // The same question about a cell: is the tile *in* it solid. A cell off the
    // map is not solid — a game that treats the outside as a wall decides that
    // itself, because "the edge of the map is a wall" and "the map continues
    // past what is loaded" are both true of real games.
    bool solid_at(int layer, int x, int y) const;

    TileInfo tile_info(int id) const;

    // Which neighbours of a cell share its group, as the bits at the top of
    // this file. A cell off the map counts as matching when `outside_matches`
    // is true. An empty cell has no group and answers 0.
    std::uint8_t neighbour_mask(int layer, int x, int y, bool outside_matches = true) const;

    // What one cell actually draws as — the per-cell answer, where
    // `tile_frame()` is the per-id one. For an autotiled cell this is the
    // neighbourhood lookup; for every other cell it is `tile_frame()` of
    // whatever is in it. `-1` for an empty cell, which draws nothing.
    //
    // This is what `draw()` calls, so a game that wants to know what the map
    // will look like — an editor, a minimap, a test — asks the same question
    // the renderer does rather than a copy of it.
    int tile_frame_at(int layer, int x, int y) const;

    // How many ids carry properties. Not a count of tiles in the map.
    int tile_type_count() const { return static_cast<int>(info_.size()); }

    // ------------------------------------------------------- where things are

    // The world position of a cell's top-left corner, and of its middle. The
    // middle is what a sprite wants, since `Sprite::centre` is a centre.
    Vec2 tile_corner(int x, int y) const;
    Vec2 tile_centre(int x, int y) const;

    // Which cell a world position is in. May be outside the map.
    TileCoord tile_at(Vec2 world) const;

    // Which cells a rectangle touches. See `tile_range()` above for what
    // "touches" means exactly, and why it is generous.
    TileRange visible_range(Vec2 view_min, Vec2 view_max) const;

    // ---------------------------------------------------------------- drawing

    // Queues every visible tile of every visible layer into the batch and
    // returns how many were queued. Nothing is drawn until the batch is
    // flushed, so a game may draw a map, its characters and its effects into
    // one batch and get one draw call for the lot.
    //
    // **What draws over what is `sort_layer`, and the batch is what applies
    // it.** Every tile carries its layer's number into `Sprite::layer`, so the
    // map interleaves with everything else in the frame rather than being a
    // block that is all in front or all behind.
    //
    // The atlas is an argument rather than something the map holds, so two
    // layers may use two different tilesets by calling `draw_layer()` twice —
    // and so that nothing here owns a texture.
    size_t draw(SpriteBatch& batch, const TextureAtlas& atlas, Vec2 view_min,
                Vec2 view_max) const;

    // One layer of the above.
    size_t draw_layer(SpriteBatch& batch, const TextureAtlas& atlas, int layer, Vec2 view_min,
                      Vec2 view_max) const;

    // What the last `draw()` did: how many cells it looked at against how many
    // it drew. The ratio of `last_considered()` to width * height * layers is
    // the culling working, and is what `examples/15_tilemap` puts on screen —
    // the whole point of culling being that you cannot otherwise tell.
    size_t last_drawn() const { return last_drawn_; }
    size_t last_considered() const { return last_considered_; }

private:
    TileLayer*       layer_ptr(int index);
    const TileLayer* layer_ptr(int index) const;

    // One layer into the batch, adding to the counters rather than resetting
    // them. The two public forms above own when they are reset, which is the
    // only reason this is separate from `draw_layer()`.
    size_t draw_one(SpriteBatch& batch, const TextureAtlas& atlas, int layer, Vec2 view_min,
                    Vec2 view_max) const;

    // The same three questions as `tile()`, `neighbour_mask()` and
    // `tile_frame_at()`, with the layer already resolved. The draw loop walks
    // thousands of cells of one layer, and looking that layer up again for
    // every neighbour of every cell would be the only expensive thing in it.
    int          tile_at_cell(const TileLayer& layer, int x, int y) const;
    std::uint8_t neighbour_mask_of(const TileLayer& layer, int x, int y,
                                   bool outside_matches) const;
    int          frame_of_cell(const TileLayer& layer, int x, int y) const;

    // Grows the property table so `id` has an entry, filling anything new with
    // "draws as itself, not solid".
    void ensure_info(int id);

    int  width_  = 0;
    int  height_ = 0;
    Vec2 tile_size_{ 1.0f, 1.0f };
    Vec2 origin_{ 0.0f, 0.0f };

    std::vector<TileLayer> layers_;
    std::vector<TileInfo>  info_;

    // Drawing is const, and these are the one thing about it worth reading
    // back. Same reasoning as SpriteBatch's counters.
    mutable size_t last_drawn_      = 0;
    mutable size_t last_considered_ = 0;
};

}  // namespace d1::render2d
