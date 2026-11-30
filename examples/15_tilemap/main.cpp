// examples/15_tilemap/main.cpp
//
// Step 15 - tilemaps, and the first step that is mostly made of earlier steps.
// There is a 256x256 map here, which is 65,536 cells on the ground layer and
// 196,608 across all three. A frame looks at 2,952 of them and draws about
// 1,300, in one draw call. Press B and the map becomes 2048x2048 - 12,582,912
// cells, sixty-four times as many - and those numbers do not move.
//
// **Press F and fly away.** That is the whole example. F freezes the rectangle
// the map is culled against, so the camera keeps moving while the culling does
// not, and the world gets sliced along an edge that is normally exactly where
// you cannot see it. Culling is invisible by definition - if it is working, the
// picture is identical - so the only way to show it is to break the link
// between what you can see and what is being drawn. `07_camera` does the same
// thing with a frustum.
//
// The counters in the corner say it in numbers: **considered** against
// **drawn** against the whole map. Scrolling changes the first two and never
// the third.
//
// **The water and the torches are step 14 driving step 15.** Every water cell
// in the map is the same tile id, and one `Animator2D` answers what it draws
// as. So a single line moves every water tile in the world at once:
//
//     map.set_tile_frame(tile_water, water.frame());
//
// Nothing in `render2d/` knows what an animator is - the map holds a number
// and the example decides what puts it there.
//
// **The three layers are separate grids.** 1, 2 and 3 toggle them. Turning the
// roofs off shows the huts are furnished inside, which is what a game does when
// the player walks through a door - and R fades them instead, which is the
// layer tint rather than the visibility flag.
//
// **C shows what the solver cannot use yet.** The solid flag is stored per tile
// *type*, so marking stone solid marks every stone cell in the map. Nothing in
// the engine reads it: there is no collision until Phase 5, and this overlay is
// the example proving the flag survived rather than the engine using it.
//
// **Left-drag to paint, and watch the edges appear.** The path and the cliffs
// are autotiled: the map holds one id for the whole terrain, and which of the
// sixteen path tiles or forty-seven cliff tiles a cell draws is decided while
// drawing, from whichever neighbours turn out to be the same terrain. Drag a
// line of path across the grass and its corners, ends and junctions build
// themselves. **T turns it off**, which draws the same cells from what is
// literally in them - one flat tile - and is the clearest way to see what the
// feature is worth.
//
// The sheet for both is drawn in code from `autotile_mask_for()`, which is the
// engine's own numbering. So the pictures and the renderer cannot disagree
// about what tile 33 means: they are reading the same function.
//
// Controls:  WASD / arrows scroll | Shift faster | F freeze the culling
//            LEFT-DRAG paint | RIGHT-DRAG erase | Tab brush | T autotiling
//            1 2 3 layers | R fade the roofs | C solid | P pause | B big map
//            F1 panel | Esc quit
//
// The console works here and in the terminal you launched from:
//
//     printf 'stats\nfreeze on\nscroll 4000 4000\nstats\nquit\n' | ./15_tilemap
//
// ...but feed those a second apart, or every one of them lands in the same
// frame and `stats` reports what the frame before the scroll looked like.

#include "d1/anim/animator2d.h"
#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/core/random.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "d1/math/noise.h"
#include "d1/math/scalar.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"
#include "d1/render2d/texture_atlas.h"
#include "d1/render2d/tilemap.h"

#include <imgui.h>

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <functional>
#include <string>
#include <vector>

namespace {

using d1::Vec2;
using d1::Vec4;
using d1::render2d::Tilemap;
using d1::render2d::TileRange;

// The sheet: sixteen 16-pixel cells in an 8x2 grid, drawn in code so the
// example needs no art. Tiles are drawn at 32 units, so everything is at 2x
// with Nearest filtering - which is also the case where TextureAtlas::uv()'s
// half-texel inset matters most, since a seam would be two pixels wide.
constexpr int cell    = 16;
constexpr int columns = 8;
constexpr int rows    = 10;
constexpr int sheet_w = cell * columns;
constexpr int sheet_h = cell * rows;

// Tile ids. These double as atlas cells, which is the common case - the two
// only come apart for the animated ones, where the id is the *first* cell and
// the animator moves what it draws as.
constexpr int tile_grass  = 0;
constexpr int tile_flower = 1;
constexpr int tile_sand   = 2;
constexpr int tile_stone  = 3;   // solid
constexpr int tile_water  = 4;   // cells 4..7
constexpr int tile_torch  = 8;   // cells 8..11
constexpr int tile_tree   = 12;
constexpr int tile_bush   = 13;
constexpr int tile_roof   = 14;
constexpr int tile_wall   = 15;  // solid

// The two autotiled terrains. Each id is also where its run of tiles starts in
// the sheet, which is a convenience rather than a rule — the id is just a
// number, and `Autotile::first_frame` is what says where its pictures are.
constexpr int tile_path  = 16;   // cells 16..31, the sixteen-tile edge scheme
constexpr int tile_cliff = 32;   // cells 32..78, the forty-seven-tile one, solid

std::uint32_t rgba(int r, int g, int b, int a = 255) {
    return std::uint32_t(r) | std::uint32_t(g) << 8 | std::uint32_t(b) << 16
         | std::uint32_t(a) << 24;
}

// One autotile tile, drawn from the arrangement it is supposed to mean.
//
// This is the part worth reading. The sheet is not laid out by hand against a
// remembered numbering — every tile asks `autotile_mask_for(index, scheme)`
// which neighbours it stands for, and draws itself to match. So the sheet and
// the renderer cannot disagree about what tile 33 means: they are both reading
// the same function. Get the numbering wrong and every tile is still correct.
//
// Each quadrant of the cell looks at its own two edges and its own corner:
//
//   both edges and the corner   solid to the cell's edge
//   both edges, no corner       solid, with a notch bitten out of the corner
//   one edge                    solid, with a straight border on the other side
//   neither                     a chamfered outer corner
void paint_autotile(const std::function<void(int, int, std::uint32_t)>& put, int index,
                    d1::render2d::AutotileScheme scheme, std::uint32_t fill,
                    std::uint32_t edge, std::uint32_t background) {
    namespace r = d1::render2d;
    const std::uint8_t mask = r::autotile_mask_for(index, scheme);
    const bool corners      = scheme == r::AutotileScheme::Corners;
    constexpr int border    = 3;   // how far a missing neighbour cuts in

    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            const bool north = y < cell / 2;
            const bool west  = x < cell / 2;

            const std::uint8_t edge_v = north ? r::neighbour_n : r::neighbour_s;
            const std::uint8_t edge_h = west ? r::neighbour_w : r::neighbour_e;
            const std::uint8_t corner = north ? (west ? r::neighbour_nw : r::neighbour_ne)
                                              : (west ? r::neighbour_sw : r::neighbour_se);

            const bool has_v = (mask & edge_v) != 0;
            const bool has_h = (mask & edge_h) != 0;
            // With only four neighbours there is no corner to consult, so two
            // edges meeting means a filled corner.
            const bool has_c = corners ? (mask & corner) != 0 : (has_v && has_h);

            // Distance from the middle of the cell outward, 0 at the centre
            // and cell/2 - 1 at the rim.
            const int u = west ? (cell / 2 - 1 - x) : (x - cell / 2);
            const int v = north ? (cell / 2 - 1 - y) : (y - cell / 2);
            const int rim = cell / 2 - 1;

            bool inside = true;
            if (!has_v) inside = inside && v <= rim - border;
            if (!has_h) inside = inside && u <= rim - border;
            if (!has_v && !has_h) inside = inside && (u + v) <= 2 * (rim - border) - 1;
            if (has_v && has_h && !has_c) inside = inside && !(u > rim - border && v > rim - border);
            if (!inside) {
                // What is *not* the terrain. Transparent for a tile that
                // overlays a ground layer, so whatever is under it shows
                // through; the surrounding colour for one that is the ground
                // itself, since nothing would be behind it.
                if (background != 0u) put(x, y, background);
                continue;
            }

            // A lighter lip wherever the terrain actually ends, so the shape of
            // the tile is visible rather than a flat blob.
            const bool lip = (!has_v && v == rim - border) || (!has_h && u == rim - border)
                          || (has_v && has_h && !has_c && u == rim - border
                              && v == rim - border);
            put(x, y, lip ? edge : fill);
        }
    }
}

std::vector<std::uint32_t> draw_sheet() {
    std::vector<std::uint32_t> pixels(size_t(sheet_w) * size_t(sheet_h), 0u);

    const auto put = [&](int frame, int x, int y, std::uint32_t colour) {
        if (x < 0 || y < 0 || x >= cell || y >= cell) return;
        const int ox = (frame % columns) * cell;
        const int oy = (frame / columns) * cell;
        pixels[size_t(oy + y) * size_t(sheet_w) + size_t(ox + x)] = colour;
    };
    const auto flat = [&](int frame, std::uint32_t colour) {
        for (int y = 0; y < cell; ++y) {
            for (int x = 0; x < cell; ++x) put(frame, x, y, colour);
        }
    };

    d1::Random rng(0x7113ULL);

    // Grass, and grass with something growing in it.
    flat(tile_grass, rgba(74, 122, 62));
    for (int i = 0; i < 40; ++i) {
        put(tile_grass, rng.range_int(0, cell - 1), rng.range_int(0, cell - 1), rgba(66, 110, 56));
    }
    flat(tile_flower, rgba(74, 122, 62));
    for (int i = 0; i < 24; ++i) {
        put(tile_flower, rng.range_int(0, cell - 1), rng.range_int(0, cell - 1), rgba(66, 110, 56));
    }
    for (int i = 0; i < 5; ++i) {
        const int x = rng.range_int(2, cell - 3), y = rng.range_int(2, cell - 3);
        put(tile_flower, x, y, rgba(226, 198, 88));
        put(tile_flower, x, y - 1, rgba(210, 120, 130));
    }

    // Sand.
    flat(tile_sand, rgba(196, 174, 122));
    for (int i = 0; i < 30; ++i) {
        put(tile_sand, rng.range_int(0, cell - 1), rng.range_int(0, cell - 1), rgba(182, 160, 110));
    }

    // Stone, with courses so the grid reads as masonry rather than a flat
    // block - which is what makes a wall look solid before anything says it is.
    flat(tile_stone, rgba(124, 124, 132));
    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            const bool course = y % 5 == 0;
            const bool joint  = (y / 5) % 2 == 0 ? x % 8 == 0 : (x + 4) % 8 == 0;
            if (course || joint) put(tile_stone, x, y, rgba(96, 96, 104));
        }
    }

    // Water, four frames. The wave moves a third of a cell each frame and wraps
    // exactly, so the loop has no seam.
    for (int f = 0; f < 4; ++f) {
        flat(tile_water + f, rgba(46, 92, 156));
        for (int x = 0; x < cell; ++x) {
            const float phase = float(x) * 0.5f + float(f) * 1.6f;
            const int   y     = int(6.0f + 3.0f * std::sin(phase));
            put(tile_water + f, x, y, rgba(88, 148, 208));
            put(tile_water + f, x, y + 1, rgba(66, 120, 184));
            const int y2 = int(12.0f + 2.0f * std::sin(phase * 0.7f + 1.0f));
            put(tile_water + f, x, y2, rgba(72, 126, 190));
        }
    }

    // A torch: the post never changes, the flame does. Four frames, and the
    // flame is drawn from a different random draw each time so it flickers
    // rather than pulsing.
    for (int f = 0; f < 4; ++f) {
        flat(tile_torch + f, rgba(74, 122, 62));
        for (int y = 8; y < cell; ++y) {
            put(tile_torch + f, 7, y, rgba(92, 66, 44));
            put(tile_torch + f, 8, y, rgba(76, 54, 36));
        }
        const int height = 4 + f % 2;
        for (int y = 0; y < height + 2; ++y) {
            const int spread = std::max(0, 2 - y / 2);
            for (int x = -spread; x <= spread + 1; ++x) {
                const bool core = y > 1 && std::abs(x) <= 1;
                put(tile_torch + f, 7 + x, 8 - y,
                    core ? rgba(255, 232, 150) : rgba(236, 148, 52));
            }
        }
    }

    // A tree and a bush, both drawn over transparent rather than over grass -
    // they sit on the decoration layer, and whatever is underneath shows
    // through. That is the layer doing the work, not the picture.
    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            const float dx = float(x) - 7.5f, dy = float(y) - 6.0f;
            const float d  = std::sqrt(dx * dx + dy * dy * 1.3f);
            if (d < 5.5f) put(tile_tree, x, y, rgba(42, 86, 46));
            if (d < 4.0f) put(tile_tree, x, y, rgba(54, 104, 54));
            if (y >= 11 && (x == 7 || x == 8)) put(tile_tree, x, y, rgba(84, 58, 38));

            const float bd = std::sqrt(dx * dx + (float(y) - 9.0f) * (float(y) - 9.0f));
            if (bd < 3.5f) put(tile_bush, x, y, rgba(60, 110, 58));
            if (bd < 2.2f) put(tile_bush, x, y, rgba(72, 126, 66));
        }
    }

    // Roof and plank wall.
    flat(tile_roof, rgba(150, 74, 60));
    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            if (y % 4 == 0) put(tile_roof, x, y, rgba(120, 56, 46));
            if ((y / 4) % 2 == 0 ? x % 6 == 0 : (x + 3) % 6 == 0) {
                put(tile_roof, x, y, rgba(132, 62, 50));
            }
        }
    }
    flat(tile_wall, rgba(126, 94, 62));
    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            if (x % 5 == 0) put(tile_wall, x, y, rgba(102, 74, 48));
        }
    }

    // The two autotile sheets: sixteen path tiles, then forty-seven cliff ones.
    // The path overlays whatever ground it crosses, so everything that is not
    // path is left transparent.
    for (int i = 0; i < d1::render2d::autotile_edge_tiles; ++i) {
        const int frame = tile_path + i;
        paint_autotile([&](int x, int y, std::uint32_t c) { put(frame, x, y, c); }, i,
                       d1::render2d::AutotileScheme::Edges, rgba(186, 164, 112),
                       rgba(214, 196, 150), 0u);
    }
    // The cliff *is* the ground, so it is opaque and its margins are the grass
    // it borders — which is what a real tileset's transition tiles are.
    for (int i = 0; i < d1::render2d::autotile_corner_tiles; ++i) {
        const int frame = tile_cliff + i;
        paint_autotile([&](int x, int y, std::uint32_t c) { put(frame, x, y, c); }, i,
                       d1::render2d::AutotileScheme::Corners, rgba(124, 124, 132),
                       rgba(168, 168, 178), rgba(74, 122, 62));
    }

    return pixels;
}

// --------------------------------------------------------------------------
// The map. Terrain from fBm, decoration from a second field, and a few huts
// stamped in - which is three layers doing three different jobs rather than
// one layer with everything in it.

struct Layers {
    int ground = -1;
    int detail = -1;
    int roof   = -1;
};

void build_map(Tilemap& map, Layers& layers, int size, std::uint32_t seed) {
    map.create(size, size, { 32.0f, 32.0f });
    layers.ground = map.add_layer("ground", 0);
    layers.detail = map.add_layer("detail", 1);
    layers.roof   = map.add_layer("roof", 2);

    // Solid is a property of the *type*, so these lines mark every stone, plank
    // and cliff cell in the map, however many there turn out to be.
    map.set_solid(tile_stone, true);
    map.set_solid(tile_wall, true);
    map.set_solid(tile_cliff, true);

    // The two autotiled terrains. A path uses the sixteen-tile edge scheme,
    // which is all a one-cell-wide track needs; a cliff uses the forty-seven,
    // because a wall with no inner corners looks wrong the moment two of them
    // meet.
    //
    // `outside_matches` is the interesting one. True means a cliff running off
    // the edge of the map keeps going rather than growing a border there,
    // which is what a level that continues past the screen wants.
    map.set_autotile(tile_path, { .first_frame     = tile_path,
                                  .scheme          = d1::render2d::AutotileScheme::Edges,
                                  .outside_matches = false });
    map.set_autotile(tile_cliff, { .first_frame     = tile_cliff,
                                   .scheme          = d1::render2d::AutotileScheme::Corners,
                                   .outside_matches = true });

    const d1::FractalSettings land{ .octaves = 4, .lacunarity = 2.0f, .gain = 0.5f, .seed = seed };
    const d1::FractalSettings scatter{ .octaves = 2, .lacunarity = 2.0f, .gain = 0.5f,
                                       .seed = seed ^ 0x9e3779b9u };

    std::vector<int> ground(size_t(size) * size_t(size), d1::render2d::empty_tile);
    std::vector<int> detail(size_t(size) * size_t(size), d1::render2d::empty_tile);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const Vec2  at{ float(x) * 0.045f, float(y) * 0.045f };
            const float height = d1::fbm_2d(at, land);
            const float where  = d1::fbm_2d({ at.x * 3.1f, at.y * 3.1f }, scatter);
            const size_t index = size_t(y) * size_t(size) + size_t(x);

            if (height < -0.18f) {
                ground[index] = tile_water;
            } else if (height < -0.10f) {
                ground[index] = tile_sand;
            } else if (height > 0.32f) {
                // The autotiled one. Nothing here says which of the 47 tiles a
                // cell gets — that is decided while drawing, from whichever
                // neighbours turn out to be cliff too.
                ground[index] = tile_cliff;
            } else {
                ground[index] = where > 0.45f ? tile_flower : tile_grass;
            }

            // Trees cluster where the second field is high and the ground is
            // grass, so woods come out in patches rather than sprinkled.
            if (ground[index] == tile_grass || ground[index] == tile_flower) {
                if (where > 0.30f) {
                    detail[index] = tile_tree;
                } else if (where < -0.42f) {
                    detail[index] = tile_bush;
                }
            }
        }
    }

    map.set_layer_tiles(layers.ground, ground);
    map.set_layer_tiles(layers.detail, detail);

    // Huts: plank walls and a wooden floor on the ground layer, a roof over the
    // top, and a torch either side of the door. Turning the roof layer off is
    // what shows they are furnished, which is the whole point of them being
    // here - so one has to be *on screen* rather than somewhere in 65,536
    // cells. Hence the village below, placed where the camera starts.
    const auto stamp_hut = [&](int hx, int hy, int hw, int hh) {
        for (int y = hy; y < hy + hh; ++y) {
            for (int x = hx; x < hx + hw; ++x) {
                const bool edge = x == hx || x == hx + hw - 1 || y == hy || y == hy + hh - 1;
                const bool door = y == hy + hh - 1 && x == hx + hw / 2;
                map.set_tile(layers.ground, x, y, edge && !door ? tile_wall : tile_sand);
                map.set_tile(layers.detail, x, y, d1::render2d::empty_tile);
                map.set_tile(layers.roof, x, y, tile_roof);
            }
        }
        map.set_tile(layers.detail, hx + hw / 2 - 1, hy + hh - 1, tile_torch);
        map.set_tile(layers.detail, hx + hw / 2 + 1, hy + hh - 1, tile_torch);
    };

    // The village. Its ground is levelled to grass first, so it never lands in
    // a lake whatever the noise did, and it sits under the opening view.
    const int start_x = int(float(size) * 0.35f);
    const int start_y = int(float(size) * 0.35f);
    for (int y = start_y; y < std::min(size, start_y + 24); ++y) {
        for (int x = start_x; x < std::min(size, start_x + 42); ++x) {
            if (map.tile(layers.ground, x, y) == tile_water
                || map.tile(layers.ground, x, y) == tile_cliff) {
                map.set_tile(layers.ground, x, y, tile_grass);
            }
        }
    }
    const int village[][4] = {
        { 4, 3, 7, 5 }, { 14, 2, 6, 5 }, { 24, 4, 8, 6 },
        { 6, 12, 6, 6 }, { 17, 13, 7, 5 }, { 28, 14, 6, 5 },
    };
    for (const auto& hut : village) {
        const int hx = start_x + hut[0], hy = start_y + hut[1];
        if (hx + hut[2] >= size || hy + hut[3] >= size) continue;
        stamp_hut(hx, hy, hut[2], hut[3]);
    }

    // A path joining the huts, laid down as a single id. Every corner, end and
    // junction you can see in it is decided at draw time — nothing below picks
    // a tile.
    // The path goes on the *detail* layer, not the ground: its tiles are
    // transparent wherever they are not path, so it shows the grass, sand or
    // whatever else it happens to cross. Autotiling does not care which layer
    // it is on — the neighbourhood is read from the layer being drawn.
    const auto lay_path = [&](int x0, int y0, int x1, int y1) {
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
            if (map.tile(layers.ground, x, y0) == tile_wall) continue;
            map.set_tile(layers.detail, x, y0, tile_path);
        }
        for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y) {
            if (map.tile(layers.ground, x1, y) == tile_wall) continue;
            map.set_tile(layers.detail, x1, y, tile_path);
        }
    };
    lay_path(start_x + 2, start_y + 10, start_x + 36, start_y + 10);
    lay_path(start_x + 7, start_y + 8, start_x + 7, start_y + 20);
    lay_path(start_x + 17, start_y + 10, start_x + 17, start_y + 19);
    lay_path(start_x + 27, start_y + 3, start_x + 27, start_y + 14);
    lay_path(start_x + 12, start_y + 20, start_x + 31, start_y + 20);

    // And scattered ones over the rest of the map, for anywhere you scroll to.
    d1::Random rng(seed | 1u);
    const int  huts = std::max(4, size / 12);
    for (int i = 0; i < huts; ++i) {
        const int hw = rng.range_int(5, 8);
        const int hh = rng.range_int(4, 6);
        const int hx = rng.range_int(2, std::max(3, size - hw - 3));
        const int hy = rng.range_int(2, std::max(3, size - hh - 3));

        // Only on dry flat ground, so huts do not end up in a lake.
        bool dry = true;
        for (int y = hy; y < hy + hh && dry; ++y) {
            for (int x = hx; x < hx + hw; ++x) {
                const int under = map.tile(layers.ground, x, y);
                if (under == tile_water || under == tile_cliff) { dry = false; break; }
            }
        }
        if (dry) stamp_hut(hx, hy, hw, hh);
    }
}

// --------------------------------------------------------------------------

struct Tweak {
    Vec2  scroll{ 0.0f, 0.0f };
    float speed = 700.0f;

    bool frozen = false;
    Vec2 frozen_min{ 0.0f, 0.0f };
    Vec2 frozen_max{ 0.0f, 0.0f };

    bool  show_solid = false;
    bool  paused     = false;
    float roof_fade  = 1.0f;

    // Painting, which is the point of the autotiling: lay one id down and
    // watch the edges appear. `autotiling` off re-registers nothing — it puts
    // both terrains back on a single fixed tile, so the same map draws as the
    // blocks it literally contains.
    int  brush      = tile_path;
    bool autotiling = true;
    int  painted    = 0;

    // Which layer the brush paints into. The path overlays the ground, so it
    // belongs on `detail`; everything else *is* the ground.
    bool brush_on_detail = true;

    int map_size = 256;

    // Read back after each frame, so the panel and the console agree.
    size_t drawn      = 0;
    size_t considered = 0;
    size_t draw_calls = 0;
};

struct Commands {
    Tweak*       tweak   = nullptr;
    d1::Console* console = nullptr;
    d1::Window*  window  = nullptr;
    d1::DebugUI* ui      = nullptr;
    Tilemap*     map     = nullptr;
    Layers*      layers  = nullptr;
    bool*        rebuild = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

void cmd_scroll(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 2) {
        c.tweak->scroll = { float(std::atof(argv[1])), float(std::atof(argv[2])) };
    }
    c.console->print(std::format("scroll {:.0f}, {:.0f}", double(c.tweak->scroll.x),
                                 double(c.tweak->scroll.y)));
}

void cmd_freeze(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->frozen = argc > 1 ? parse_switch(argv[1], c.tweak->frozen) : !c.tweak->frozen;
    c.console->print(c.tweak->frozen ? "culling frozen - scroll away and watch the map get cut"
                                     : "culling follows the camera again");
}

void cmd_layer(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        const std::string which(argv[1]);
        int index = -1;
        if (which == "ground") index = c.layers->ground;
        else if (which == "detail") index = c.layers->detail;
        else if (which == "roof") index = c.layers->roof;
        if (index >= 0) {
            const bool on = argc > 2 ? parse_switch(argv[2], c.map->layer_visible(index))
                                     : !c.map->layer_visible(index);
            c.map->set_layer_visible(index, on);
        }
    }
    c.console->print(std::format("ground {}, detail {}, roof {}",
                                 c.map->layer_visible(c.layers->ground) ? "on" : "off",
                                 c.map->layer_visible(c.layers->detail) ? "on" : "off",
                                 c.map->layer_visible(c.layers->roof) ? "on" : "off"));
}

// Turning autotiling off and on again, which is what makes the difference
// visible: the same cells, drawn from what is in them rather than from what is
// next to them.
void apply_autotiling(Tilemap& map, bool on) {
    namespace r = d1::render2d;
    if (on) {
        map.set_autotile(tile_path, { .first_frame     = tile_path,
                                      .scheme          = r::AutotileScheme::Edges,
                                      .outside_matches = false });
        map.set_autotile(tile_cliff, { .first_frame     = tile_cliff,
                                       .scheme          = r::AutotileScheme::Corners,
                                       .outside_matches = true });
    } else {
        map.clear_autotile(tile_path);
        map.clear_autotile(tile_cliff);
        // With autotiling off the id falls back to tile_frame(), so point both
        // at the one tile of their sheet that has every neighbour: the middle
        // of a solid block.
        map.set_tile_frame(tile_path,
                           tile_path + r::autotile_index(255, r::AutotileScheme::Edges));
        map.set_tile_frame(tile_cliff,
                           tile_cliff + r::autotile_index(255, r::AutotileScheme::Corners));
    }
}

void cmd_autotile(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->autotiling =
        argc > 1 ? parse_switch(argv[1], c.tweak->autotiling) : !c.tweak->autotiling;
    apply_autotiling(*c.map, c.tweak->autotiling);
    c.console->print(c.tweak->autotiling
                         ? "autotiling on - every cell drawn from its neighbours"
                         : "autotiling off - every cell drawn from what is in it");
}

void set_brush(Tweak& tweak, int id) {
    tweak.brush           = id;
    tweak.brush_on_detail = id == tile_path;
}

void cmd_brush(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        const std::string which(argv[1]);
        if (which == "path") set_brush(*c.tweak, tile_path);
        else if (which == "cliff") set_brush(*c.tweak, tile_cliff);
        else if (which == "grass") set_brush(*c.tweak, tile_grass);
        else if (which == "water") set_brush(*c.tweak, tile_water);
    }
    c.console->print(std::format("brush is tile {}, on the {} layer", c.tweak->brush,
                                 c.tweak->brush_on_detail ? "detail" : "ground"));
}

void cmd_paint(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 2) {
        const int x     = std::atoi(argv[1]);
        const int y     = std::atoi(argv[2]);
        const int layer = c.tweak->brush_on_detail ? c.layers->detail : c.layers->ground;
        c.map->set_tile(layer, x, y, c.tweak->brush);
        ++c.tweak->painted;
        c.console->print(std::format("cell ({}, {}) is tile {}, drawn as {}", x, y,
                                     c.map->tile(layer, x, y),
                                     c.map->tile_frame_at(layer, x, y)));
    } else {
        c.console->print("paint <x> <y>");
    }
}

void cmd_mask(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc <= 2) { c.console->print("mask <x> <y>"); return; }
    const int x     = std::atoi(argv[1]);
    const int y     = std::atoi(argv[2]);
    const int layer = c.tweak->brush_on_detail ? c.layers->detail : c.layers->ground;
    c.console->print(std::format(
        "cell ({}, {}) holds tile {}; neighbours {}; draws sheet cell {}", x, y,
        c.map->tile(layer, x, y), c.map->neighbour_mask(layer, x, y),
        c.map->tile_frame_at(layer, x, y)));
}

void cmd_solid(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->show_solid =
        argc > 1 ? parse_switch(argv[1], c.tweak->show_solid) : !c.tweak->show_solid;
    c.console->print(c.tweak->show_solid ? "solid tiles marked" : "solid overlay off");
}

void cmd_pause(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->paused = argc > 1 ? parse_switch(argv[1], c.tweak->paused) : !c.tweak->paused;
    c.console->print(c.tweak->paused ? "animation paused" : "animation running");
}

void cmd_big(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->map_size = argc > 1 ? std::clamp(std::atoi(argv[1]), 16, 2048) : 2048;
    *c.rebuild        = true;
    c.console->print(std::format("rebuilding at {} x {}", c.tweak->map_size, c.tweak->map_size));
}

void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    const size_t total = size_t(c.map->width()) * size_t(c.map->height())
                       * size_t(c.map->layer_count());
    c.console->print(std::format(
        "map {}x{} in {} layers = {} cells; last frame looked at {} and drew {} in {} draw "
        "call{}; scroll {:.0f}, {:.0f}{}",
        c.map->width(), c.map->height(), c.map->layer_count(), total, c.tweak->considered,
        c.tweak->drawn, c.tweak->draw_calls, c.tweak->draw_calls == 1 ? "" : "s",
        double(c.tweak->scroll.x), double(c.tweak->scroll.y),
        c.tweak->frozen ? ", culling frozen" : ""));
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.ui->set_visible(argc > 1 ? parse_switch(argv[1], c.ui->visible()) : !c.ui->visible());
    c.console->print(c.ui->visible() ? "panel on" : "panel off");
}

void cmd_quit(void* user, int, const char* const*) {
    static_cast<Commands*>(user)->window->request_close();
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 15 tilemap",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = false,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    d1::DebugUI ui;
    if (!ui.create(window)) return 1;

    d1::render2d::SpriteBatch batch;
    if (!batch.create()) return 1;

    d1::render2d::ShapeRenderer shapes;
    if (!shapes.create()) return 1;

    d1::render2d::GlyphAtlas glyphs;
    if (!glyphs.create(512)) return 1;

    d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    if (!font.ok()) {
        d1::log_error("no font, so no labels");
        return 1;
    }

    const std::vector<std::uint32_t> sheet_pixels = draw_sheet();
    const d1::gfx::Texture2D sheet = d1::gfx::Texture2D::from_pixels(
        { .width      = sheet_w,
          .height     = sheet_h,
          .format     = d1::gfx::TextureFormat::RGBA8,
          .min_filter = d1::gfx::Filter::Nearest,
          .mag_filter = d1::gfx::Filter::Nearest },
        sheet_pixels.data());
    const d1::render2d::TextureAtlas tiles =
        d1::render2d::TextureAtlas::from_grid(sheet, cell, cell);

    Tweak   tweak;
    Tilemap map;
    Layers  layers;
    build_map(map, layers, tweak.map_size, 1337u);

    // Start somewhere with something on it rather than in the top-left corner.
    tweak.scroll = { map.world_size().x * 0.35f, map.world_size().y * 0.35f };

    // ---- the animated tiles, which are step 14 ----
    d1::anim::Animator2D water;
    water.add_clip("flow", { .first_frame = tile_water, .frame_count = 4, .fps = 5.0f });
    water.play("flow");

    d1::anim::Animator2D torch;
    torch.add_clip("flicker", { .first_frame = tile_torch, .frame_count = 4, .fps = 11.0f });
    torch.play("flicker");

    bool rebuild_requested = false;

    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("left", d1::Key::A);
    actions.bind("left", d1::Key::Left);
    actions.bind("right", d1::Key::D);
    actions.bind("right", d1::Key::Right);
    actions.bind("up", d1::Key::W);
    actions.bind("up", d1::Key::Up);
    actions.bind("down", d1::Key::S);
    actions.bind("down", d1::Key::Down);
    actions.bind("freeze", d1::Key::F);
    actions.bind("solid", d1::Key::C);
    actions.bind("pause", d1::Key::P);
    actions.bind("roof_fade", d1::Key::R);
    actions.bind("big", d1::Key::B);
    actions.bind("autotile", d1::Key::T);
    actions.bind("brush", d1::Key::Tab);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::log_info("controls:  WASD / arrows scroll | Shift faster | F freeze the culling");
    d1::log_info("           1 2 3 layers | R fade the roofs | C solid | P pause | B big map");
    d1::log_info("press F, then scroll: the map gets cut where the culling stopped following");

    Commands    commands;
    d1::Console console;
    commands.tweak   = &tweak;
    commands.console = &console;
    commands.window  = &window;
    commands.ui      = &ui;
    commands.map     = &map;
    commands.layers  = &layers;
    commands.rebuild = &rebuild_requested;

    console.add_command("scroll", "scroll [x y] - where the camera is", &cmd_scroll, &commands);
    console.add_command("freeze", "freeze [on|off] - stop the culling following the camera",
                        &cmd_freeze, &commands);
    console.add_command("layer", "layer [ground|detail|roof] [on|off]", &cmd_layer, &commands);
    console.add_command("autotile", "autotile [on|off] - draw cells from their neighbours",
                        &cmd_autotile, &commands);
    console.add_command("brush", "brush [path|cliff|grass|water] - what the mouse paints",
                        &cmd_brush, &commands);
    console.add_command("paint", "paint <x> <y> - put the brush in one cell", &cmd_paint,
                        &commands);
    console.add_command("mask", "mask <x> <y> - the neighbours a cell sees, and what it draws",
                        &cmd_mask, &commands);
    console.add_command("solid", "solid [on|off] - mark the tiles Phase 5 will collide with",
                        &cmd_solid, &commands);
    console.add_command("pause", "pause [on|off] - the animated tiles", &cmd_pause, &commands);
    console.add_command("big", "big [n] - rebuild the map n cells square", &cmd_big, &commands);
    console.add_command("stats", "stats - cells considered, drawn and in the map", &cmd_stats,
                        &commands);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("try: 'freeze on' then 'scroll 4000 4000' then 'stats'.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::Profiler   profiler;
    d1::FrameTimer timer;
    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;
    std::vector<d1::render2d::PlacedGlyph> glyph_scratch;

    ui.set_visible(false);

    while (!window.should_close()) {
        profiler.begin_frame();
        {
            D1_PROFILE(profiler, "events");
            input.begin_frame();
            window.poll_events(input);
            timer.begin_frame();
            std::string typed;
            while (terminal.poll_line(typed)) console.run(typed);
        }

        const float dt     = static_cast<float>(timer.delta());
        const float width  = static_cast<float>(window.width());
        const float height = static_cast<float>(window.height());
        frame_ms[static_cast<size_t>(frame_cursor)] = dt * 1000.0f;
        frame_cursor = (frame_cursor + 1) % static_cast<int>(frame_ms.size());

        ui.begin();

        if (actions.pressed(input, "quit")) window.request_close();
        if (actions.pressed(input, "toggle_debug_ui")) ui.toggle_visible();

        if (!ui.wants_keyboard()) {
            const float fast = input.down(d1::Key::LeftShift) ? 3.0f : 1.0f;
            const float step = tweak.speed * fast * dt;
            if (actions.down(input, "left")) tweak.scroll.x -= step;
            if (actions.down(input, "right")) tweak.scroll.x += step;
            if (actions.down(input, "up")) tweak.scroll.y -= step;
            if (actions.down(input, "down")) tweak.scroll.y += step;

            if (actions.pressed(input, "freeze")) tweak.frozen = !tweak.frozen;
            if (actions.pressed(input, "solid")) tweak.show_solid = !tweak.show_solid;
            if (actions.pressed(input, "pause")) tweak.paused = !tweak.paused;
            if (actions.pressed(input, "roof_fade")) {
                tweak.roof_fade = tweak.roof_fade > 0.9f ? 0.35f : 1.0f;
            }
            if (actions.pressed(input, "autotile")) {
                tweak.autotiling = !tweak.autotiling;
                apply_autotiling(map, tweak.autotiling);
            }
            if (actions.pressed(input, "brush")) {
                set_brush(tweak, tweak.brush == tile_path    ? tile_cliff
                               : tweak.brush == tile_cliff   ? tile_water
                               : tweak.brush == tile_water   ? tile_grass
                                                             : tile_path);
            }
            if (actions.pressed(input, "big")) {
                tweak.map_size    = tweak.map_size >= 2048 ? 256 : 2048;
                rebuild_requested = true;
            }
            if (input.pressed(d1::Key::Num1)) {
                map.set_layer_visible(layers.ground, !map.layer_visible(layers.ground));
            }
            if (input.pressed(d1::Key::Num2)) {
                map.set_layer_visible(layers.detail, !map.layer_visible(layers.detail));
            }
            if (input.pressed(d1::Key::Num3)) {
                map.set_layer_visible(layers.roof, !map.layer_visible(layers.roof));
            }
        }

        // Painting. Held rather than clicked, so dragging lays a trail and the
        // edges appear under the cursor as it moves -- which is the whole
        // argument for autotiling in one gesture.
        if (!ui.wants_mouse()) {
            const Vec2 at{ tweak.scroll.x + input.mouse_position().x,
                           tweak.scroll.y + input.mouse_position().y };
            const d1::render2d::TileCoord cursor = map.tile_at(at);
            const int brush_layer = tweak.brush_on_detail ? layers.detail : layers.ground;
            if (map.in_bounds(cursor.x, cursor.y)) {
                if (input.down(d1::MouseButton::Left)) {
                    if (map.tile(brush_layer, cursor.x, cursor.y) != tweak.brush) {
                        map.set_tile(brush_layer, cursor.x, cursor.y, tweak.brush);
                        if (!tweak.brush_on_detail) {
                            map.set_tile(layers.detail, cursor.x, cursor.y,
                                         d1::render2d::empty_tile);
                        }
                        ++tweak.painted;
                    }
                } else if (input.down(d1::MouseButton::Right)) {
                    // Erasing clears whatever the brush would have written,
                    // which for the ground means putting grass back.
                    if (tweak.brush_on_detail) {
                        if (map.tile(layers.detail, cursor.x, cursor.y)
                            != d1::render2d::empty_tile) {
                            map.set_tile(layers.detail, cursor.x, cursor.y,
                                         d1::render2d::empty_tile);
                            ++tweak.painted;
                        }
                    } else if (map.tile(layers.ground, cursor.x, cursor.y) != tile_grass) {
                        map.set_tile(layers.ground, cursor.x, cursor.y, tile_grass);
                        ++tweak.painted;
                    }
                }
            }
        }

        if (rebuild_requested) {
            rebuild_requested = false;
            const double before = d1::now_seconds();
            build_map(map, layers, tweak.map_size, 1337u);
            d1::log_info("built {}x{} in {:.1f} ms", tweak.map_size, tweak.map_size,
                         (d1::now_seconds() - before) * 1000.0);
            tweak.scroll = { map.world_size().x * 0.35f, map.world_size().y * 0.35f };
        }

        // The camera is stopped at the edges, so the map always fills the
        // window and "nothing is drawn" is never just "you scrolled off it".
        tweak.scroll.x = d1::clamp(tweak.scroll.x, 0.0f, std::max(0.0f, map.world_size().x - width));
        tweak.scroll.y =
            d1::clamp(tweak.scroll.y, 0.0f, std::max(0.0f, map.world_size().y - height));

        {
            D1_PROFILE(profiler, "animate");
            if (!tweak.paused) {
                water.update(dt);
                torch.update(dt);
            }
            // The one line the whole animated-tile design exists for: every
            // water cell in the map, moved by one assignment.
            map.set_tile_frame(tile_water, water.frame());
            map.set_tile_frame(tile_torch, torch.frame());
        }

        map.set_layer_tint(layers.roof, { 1.0f, 1.0f, 1.0f, tweak.roof_fade });

        // The view, and the rectangle the map is culled against - which are
        // the same thing until F pulls them apart.
        const Vec2 view_min = tweak.scroll;
        const Vec2 view_max{ tweak.scroll.x + width, tweak.scroll.y + height };
        if (!tweak.frozen) {
            tweak.frozen_min = view_min;
            tweak.frozen_max = view_max;
        }
        const d1::Mat4 world_vp = d1::ortho(view_min.x, view_max.x, view_max.y, view_min.y,
                                            -1.0f, 1.0f);

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.05f, 0.06f, 0.08f });

        {
            D1_PROFILE(profiler, "tilemap");
            map.draw(batch, tiles, tweak.frozen_min, tweak.frozen_max);
        }
        tweak.drawn      = map.last_drawn();
        tweak.considered = map.last_considered();

        // The tiles go down first. Two renderers means the order of the
        // *flushes* is what decides which is on top of which - `layer`
        // only sorts within one of them - so flushing the shapes first
        // paints every overlay underneath the map, which is what the
        // first version of this example did.
        {
            D1_PROFILE(profiler, "tilemap flush");
            batch.flush(world_vp);
        }
        tweak.draw_calls = batch.last_draw_calls();

        // ---- overlays, in world space ----
        {
            D1_PROFILE(profiler, "overlays");
            if (tweak.show_solid) {
                const TileRange range = map.visible_range(tweak.frozen_min, tweak.frozen_max);
                for (int y = range.y0; y < range.y1; ++y) {
                    for (int x = range.x0; x < range.x1; ++x) {
                        if (!map.solid_at(layers.ground, x, y)) continue;
                        shapes.rect(map.tile_centre(x, y), map.tile_size(),
                                    { .colour = { 1.0f, 0.3f, 0.25f, 0.35f }, .layer = 8 });
                    }
                }
            }

            // The frozen rectangle, drawn where it actually is. Once the camera
            // has moved, this is the edge the map stops at.
            if (tweak.frozen) {
                const Vec2 centre{ (tweak.frozen_min.x + tweak.frozen_max.x) * 0.5f,
                                   (tweak.frozen_min.y + tweak.frozen_max.y) * 0.5f };
                const Vec2 size{ tweak.frozen_max.x - tweak.frozen_min.x,
                                 tweak.frozen_max.y - tweak.frozen_min.y };
                shapes.rect(centre, size,
                            { .colour = { 1.0f, 0.85f, 0.3f, 1.0f }, .layer = 9, .stroke = 4.0f });
            }

            // What is under the cursor, which is tile_at() and nothing else.
            const Vec2 pointer{ tweak.scroll.x + input.mouse_position().x,
                                tweak.scroll.y + input.mouse_position().y };
            const d1::render2d::TileCoord under = map.tile_at(pointer);
            if (map.in_bounds(under.x, under.y)) {
                shapes.rect(map.tile_centre(under.x, under.y), map.tile_size(),
                            { .colour = { 1.0f, 1.0f, 1.0f, 0.9f }, .layer = 10, .stroke = 2.0f });
            }
            shapes.flush(world_vp, window.width(), window.height());
        }


        // ---- labels, in screen space, which is why this is a second flush ----
        {
            D1_PROFILE(profiler, "labels");
            using d1::render2d::TextStyle;
            const auto label = [&](Vec2 pos, const std::string& text, float size = 15.0f,
                                   Vec4 colour = { 0.82f, 0.88f, 0.95f, 1.0f }) {
                TextStyle style{ .font = &font, .pixel_height = size, .colour = colour,
                                 .layer = 20 };
                d1::render2d::draw_text(batch, glyphs, style, pos, text, glyph_scratch);
            };

            const size_t total = size_t(map.width()) * size_t(map.height())
                               * size_t(map.layer_count());
            const Vec2 pointer{ tweak.scroll.x + input.mouse_position().x,
                                tweak.scroll.y + input.mouse_position().y };
            const d1::render2d::TileCoord under = map.tile_at(pointer);

            shapes.rect({ 285.0f, 78.0f }, { 550.0f, 132.0f },
                        { .colour = { 0.04f, 0.05f, 0.07f, 0.82f }, .layer = 0 }, 8.0f);

            label({ 24.0f, 26.0f },
                  std::format("{} x {} map, {} layers - {} cells", map.width(), map.height(),
                              map.layer_count(), total),
                  18.0f, { 0.95f, 0.85f, 0.45f, 1.0f });
            label({ 24.0f, 52.0f },
                  std::format("looked at {}, drew {} - {:.2f}% of the map, in {} draw call{}",
                              tweak.considered, tweak.drawn,
                              100.0 * double(tweak.drawn) / double(std::max<size_t>(total, 1)),
                              tweak.draw_calls, tweak.draw_calls == 1 ? "" : "s"));
            label({ 24.0f, 76.0f },
                  map.in_bounds(under.x, under.y)
                      ? std::format("cursor on cell ({}, {}) - ground tile {}{}", under.x, under.y,
                                    map.tile(layers.ground, under.x, under.y),
                                    map.solid_at(layers.ground, under.x, under.y) ? ", solid" : "")
                      : std::string("cursor is off the map"),
                  15.0f, { 0.68f, 0.76f, 0.86f, 1.0f });
            label({ 24.0f, 100.0f },
                  tweak.frozen
                      ? "culling FROZEN - scroll away and the map is cut at the yellow edge"
                      : "culling follows the camera - press F to freeze it",
                  15.0f,
                  tweak.frozen ? Vec4{ 1.0f, 0.85f, 0.3f, 1.0f } : Vec4{ 0.6f, 0.66f, 0.74f, 1.0f });

            // What the cell under the cursor sees, and what that picks. Drag
            // with the mouse held and watch both change.
            const int   brush_layer = tweak.brush_on_detail ? layers.detail : layers.ground;
            const char* brush_name = tweak.brush == tile_path    ? "path"
                                   : tweak.brush == tile_cliff   ? "cliff"
                                   : tweak.brush == tile_water   ? "water"
                                                                 : "grass";
            label({ 24.0f, 124.0f },
                  map.in_bounds(under.x, under.y)
                      ? std::format("neighbours {:3} -> {}   |   brush: {}   |   autotiling {}",
                                    map.neighbour_mask(brush_layer, under.x, under.y),
                                    map.tile_frame_at(brush_layer, under.x, under.y) < 0
                                        ? std::string("empty")
                                        : std::format("sheet cell {}",
                                                      map.tile_frame_at(brush_layer, under.x,
                                                                        under.y)),
                                    brush_name, tweak.autotiling ? "on" : "OFF")
                      : std::format("brush: {}   |   autotiling {}", brush_name,
                                    tweak.autotiling ? "on" : "OFF"),
                  15.0f,
                  tweak.autotiling ? Vec4{ 0.55f, 0.85f, 0.6f, 1.0f }
                                   : Vec4{ 0.95f, 0.6f, 0.45f, 1.0f });

            label({ 24.0f, height - 46.0f },
                  "LEFT-DRAG to paint, RIGHT-DRAG to erase   Tab brush   T autotiling on/off",
                  15.0f, { 0.95f, 0.85f, 0.45f, 1.0f });
            label({ 24.0f, height - 24.0f },
                  "WASD scroll   F freeze culling   1 2 3 layers   R fade roofs   C solid   "
                  "P pause   B big map",
                  15.0f, { 0.8f, 0.86f, 0.94f, 1.0f });
        }

        {
            D1_PROFILE(profiler, "text flush");
            shapes.flush(d1::ortho_2d(width, height), window.width(), window.height());
            batch.flush(d1::ortho_2d(width, height));
        }

        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(460, 420), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(790, 60), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Tilemap")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("the culling");
                    const size_t total = size_t(map.width()) * size_t(map.height())
                                       * size_t(map.layer_count());
                    ImGui::Text("%zu cells in the map", total);
                    ImGui::Text("%zu looked at, %zu drawn", tweak.considered, tweak.drawn);
                    ImGui::Text("%.3f%% of the map",
                                100.0 * double(tweak.drawn) / double(std::max<size_t>(total, 1)));
                    ImGui::Checkbox("freeze it (F)", &tweak.frozen);
                    ImGui::TextDisabled("frozen, the map is cut where the camera was");

                    ImGui::SeparatorText("layers");
                    bool ground_on = map.layer_visible(layers.ground);
                    if (ImGui::Checkbox("ground (1)", &ground_on)) {
                        map.set_layer_visible(layers.ground, ground_on);
                    }
                    bool detail_on = map.layer_visible(layers.detail);
                    if (ImGui::Checkbox("detail (2)", &detail_on)) {
                        map.set_layer_visible(layers.detail, detail_on);
                    }
                    bool roof_on = map.layer_visible(layers.roof);
                    if (ImGui::Checkbox("roof (3)", &roof_on)) {
                        map.set_layer_visible(layers.roof, roof_on);
                    }
                    ImGui::SliderFloat("roof fade (R)", &tweak.roof_fade, 0.0f, 1.0f, "%.2f");

                    ImGui::SeparatorText("tiles");
                    ImGui::Text("water draws as sheet cell %d", map.tile_frame(tile_water));
                    ImGui::Text("torch draws as sheet cell %d", map.tile_frame(tile_torch));
                    ImGui::Checkbox("paused (P)", &tweak.paused);
                    ImGui::Checkbox("mark solid tiles (C)", &tweak.show_solid);
                    ImGui::TextDisabled("solid is stored per tile type, and read by nothing");

                    ImGui::SeparatorText("autotiling");
                    if (ImGui::Checkbox("on (T)", &tweak.autotiling)) {
                        apply_autotiling(map, tweak.autotiling);
                    }
                    ImGui::Text("%d cells painted", tweak.painted);
                    ImGui::TextDisabled("left-drag paints, right-drag erases");
                    ImGui::Text("path: %d tiles, cliff: %d tiles",
                                d1::render2d::autotile_tile_count(
                                    d1::render2d::AutotileScheme::Edges),
                                d1::render2d::autotile_tile_count(
                                    d1::render2d::AutotileScheme::Corners));

                    ImGui::SeparatorText("drawn with");
                    ImGui::Text("%zu sprites in %zu draw call%s", batch.last_sprites(),
                                tweak.draw_calls, tweak.draw_calls == 1 ? "" : "s");

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Console")) {
                    static d1::ConsoleWindow console_window;
                    console_window.draw_contents(console);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Profiler")) {
                    static d1::ProfilerWindow profiler_window;
                    profiler_window.draw_contents(profiler);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::End();
        }

        d1::fps_overlay(timer.fps(), static_cast<double>(dt) * 1000.0);

        {
            D1_PROFILE(profiler, "imgui render");
            ui.end();
        }
        {
            D1_PROFILE(profiler, "swap");
            window.swap();
        }
        profiler.end_frame();
    }

    ui.destroy();
    return 0;
}
