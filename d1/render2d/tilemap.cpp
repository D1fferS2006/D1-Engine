#include "d1/render2d/tilemap.h"

#include "d1/core/log.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace d1::render2d {
namespace {

// Turning a quotient into a cell index, with the cast guarded.
//
// `int(x)` is undefined behaviour for any x an int cannot hold, NaN included —
// on this machine it quietly returns INT_MIN, which is exactly the kind of
// wrongness that survives every test. So the comparisons come first, and they
// are written as `!(a > b)` rather than `a <= b` because **every comparison
// against NaN is false**: the negation is what sends NaN down the safe branch
// instead of into the cast.
int floor_index(float quotient, int high) {
    if (!(quotient > 0.0f)) return 0;
    if (!(quotient < static_cast<float>(high))) return high;
    return static_cast<int>(std::floor(quotient));
}

int ceil_index(float quotient, int high) {
    if (!(quotient > 0.0f)) return 0;
    if (!(quotient < static_cast<float>(high))) return high;
    return static_cast<int>(std::ceil(quotient));
}

// A corner is only visible when both of its edges are filled. This one rule is
// the whole collapse from 256 arrangements to 47, and everything else about
// autotiling is a table built from it.
constexpr std::uint8_t cull(std::uint8_t mask) {
    std::uint8_t out =
        mask & (neighbour_n | neighbour_e | neighbour_s | neighbour_w);
    if ((mask & neighbour_nw) && (mask & neighbour_n) && (mask & neighbour_w)) out |= neighbour_nw;
    if ((mask & neighbour_ne) && (mask & neighbour_n) && (mask & neighbour_e)) out |= neighbour_ne;
    if ((mask & neighbour_sw) && (mask & neighbour_s) && (mask & neighbour_w)) out |= neighbour_sw;
    if ((mask & neighbour_se) && (mask & neighbour_s) && (mask & neighbour_e)) out |= neighbour_se;
    return out;
}

// The 47, built from `autotile_cull_corners` at compile time rather than typed
// out, so the table and the rule it encodes cannot disagree. Index by the raw
// eight-bit mask; the culling never runs in the draw loop.
constexpr std::array<std::uint8_t, 256> build_corner_table() {
    std::array<std::uint8_t, 256> table{};
    std::array<std::uint8_t, autotile_corner_tiles> seen{};
    int count = 0;

    for (int m = 0; m < 256; ++m) {
        const std::uint8_t canonical = cull(static_cast<std::uint8_t>(m));
        int found = -1;
        for (int i = 0; i < count; ++i) {
            if (seen[static_cast<size_t>(i)] == canonical) { found = i; break; }
        }
        if (found < 0) {
            found = count;
            seen[static_cast<size_t>(count)] = canonical;
            ++count;
        }
        table[static_cast<size_t>(m)] = static_cast<std::uint8_t>(found);
    }
    return table;
}

constexpr std::array<std::uint8_t, 256> corner_table = build_corner_table();

// And the inverse: the arrangement each of the 47 means. Built the same way,
// from the same rule.
constexpr std::array<std::uint8_t, autotile_corner_tiles> build_corner_masks() {
    std::array<std::uint8_t, autotile_corner_tiles> masks{};
    for (int m = 0; m < 256; ++m) {
        const std::uint8_t canonical = cull(static_cast<std::uint8_t>(m));
        masks[corner_table[static_cast<size_t>(m)]] = canonical;
    }
    return masks;
}

constexpr std::array<std::uint8_t, autotile_corner_tiles> corner_masks = build_corner_masks();

// The four edge bits, packed. No table: the bits *are* the index, which is the
// whole reason the sixteen-tile scheme is worth keeping alongside the other.
constexpr int edge_index(std::uint8_t mask) {
    return ((mask & neighbour_n) ? 1 : 0) | ((mask & neighbour_e) ? 2 : 0)
         | ((mask & neighbour_s) ? 4 : 0) | ((mask & neighbour_w) ? 8 : 0);
}

constexpr std::uint8_t edge_mask(int index) {
    std::uint8_t mask = 0;
    if (index & 1) mask |= neighbour_n;
    if (index & 2) mask |= neighbour_e;
    if (index & 4) mask |= neighbour_s;
    if (index & 8) mask |= neighbour_w;
    return mask;
}

}  // namespace

int autotile_tile_count(AutotileScheme scheme) {
    return scheme == AutotileScheme::Corners ? autotile_corner_tiles : autotile_edge_tiles;
}

std::uint8_t autotile_cull_corners(std::uint8_t mask) { return cull(mask); }

int autotile_index(std::uint8_t mask, AutotileScheme scheme) {
    if (scheme == AutotileScheme::Edges) return edge_index(mask);
    return corner_table[mask];
}

std::uint8_t autotile_mask_for(int index, AutotileScheme scheme) {
    if (index < 0 || index >= autotile_tile_count(scheme)) return 0;
    if (scheme == AutotileScheme::Edges) return edge_mask(index);
    return corner_masks[static_cast<size_t>(index)];
}

TileCoord tile_containing(Vec2 origin, Vec2 tile_size, Vec2 world) {
    const auto axis = [](float world_value, float origin_value, float size) {
        if (!(size > 0.0f)) return 0;
        const float quotient = (world_value - origin_value) / size;
        // NaN falls out of the first comparison, which is why it is spelled
        // `!(a > b)`: every comparison against NaN is false, so the negation
        // sends it down the clamped branch instead of into the cast. An
        // explicit `quotient != quotient` line above this was written first and
        // then removed -- it guarded the same hazard twice, so neither copy
        // could be shown to be load-bearing.
        if (!(quotient > -static_cast<float>(tile_coord_limit))) return -tile_coord_limit;
        if (!(quotient < static_cast<float>(tile_coord_limit))) return tile_coord_limit;
        return static_cast<int>(std::floor(quotient));
    };

    return { axis(world.x, origin.x, tile_size.x), axis(world.y, origin.y, tile_size.y) };
}

TileRange tile_range(Vec2 origin, Vec2 tile_size, int width, int height, Vec2 view_min,
                     Vec2 view_max) {
    TileRange range;
    if (width <= 0 || height <= 0) return range;
    if (!(tile_size.x > 0.0f) || !(tile_size.y > 0.0f)) return range;
    // A rectangle whose corners are the wrong way round is not a rectangle. It
    // sees nothing rather than being quietly repaired, because a view that
    // arrived inside out is a bug upstream and hiding it makes it harder to
    // find.
    if (!(view_max.x >= view_min.x) || !(view_max.y >= view_min.y)) return range;

    range.x0 = floor_index((view_min.x - origin.x) / tile_size.x, width);
    range.y0 = floor_index((view_min.y - origin.y) / tile_size.y, height);
    range.x1 = ceil_index((view_max.x - origin.x) / tile_size.x, width);
    range.y1 = ceil_index((view_max.y - origin.y) / tile_size.y, height);

    // There is deliberately no `x1 = max(x1, x0)` here. It was written, and
    // removing it failed nothing: both ends clamp into [0, width] and both are
    // monotonic, so x1 can never come out behind x0 once view_max >= view_min
    // has been checked above. Kept as a comment rather than as an unfailable
    // line, which is what step 8d's deleted test taught.
    return range;
}

// ---------------------------------------------------------------------------

void Tilemap::create(int width, int height, Vec2 tile_size, Vec2 origin) {
    layers_.clear();
    info_.clear();
    last_drawn_      = 0;
    last_considered_ = 0;

    if (width <= 0 || height <= 0) {
        log_error("tilemap needs a positive size, got {}x{}", width, height);
        width_  = 0;
        height_ = 0;
        return;
    }
    if (!(tile_size.x > 0.0f) || !(tile_size.y > 0.0f)) {
        log_error("tilemap needs positive tiles, got {}x{}", static_cast<double>(tile_size.x),
                  static_cast<double>(tile_size.y));
        width_  = 0;
        height_ = 0;
        return;
    }

    width_     = width;
    height_    = height;
    tile_size_ = tile_size;
    origin_    = origin;
}

// ------------------------------------------------------------------- layers

TileLayer* Tilemap::layer_ptr(int index) {
    if (index < 0 || index >= static_cast<int>(layers_.size())) return nullptr;
    return &layers_[static_cast<size_t>(index)];
}

const TileLayer* Tilemap::layer_ptr(int index) const {
    if (index < 0 || index >= static_cast<int>(layers_.size())) return nullptr;
    return &layers_[static_cast<size_t>(index)];
}

int Tilemap::add_layer(std::string_view name, int sort_layer) {
    if (!ok()) {
        log_error("tilemap: a layer was added to a map with no size");
        return -1;
    }

    TileLayer layer;
    layer.name       = std::string(name);
    layer.sort_layer = sort_layer;
    layer.tiles.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), empty_tile);
    layers_.push_back(std::move(layer));
    return static_cast<int>(layers_.size()) - 1;
}

void Tilemap::set_layer_visible(int layer, bool visible) {
    if (TileLayer* l = layer_ptr(layer)) l->visible = visible;
}

bool Tilemap::layer_visible(int layer) const {
    const TileLayer* l = layer_ptr(layer);
    return l != nullptr && l->visible;
}

void Tilemap::set_layer_tint(int layer, Vec4 tint) {
    if (TileLayer* l = layer_ptr(layer)) l->tint = tint;
}

Vec4 Tilemap::layer_tint(int layer) const {
    const TileLayer* l = layer_ptr(layer);
    return l != nullptr ? l->tint : Vec4{ 1.0f, 1.0f, 1.0f, 1.0f };
}

void Tilemap::set_layer_sort(int layer, int sort_layer) {
    if (TileLayer* l = layer_ptr(layer)) l->sort_layer = sort_layer;
}

int Tilemap::layer_sort(int layer) const {
    const TileLayer* l = layer_ptr(layer);
    return l != nullptr ? l->sort_layer : 0;
}

std::string_view Tilemap::layer_name(int layer) const {
    const TileLayer* l = layer_ptr(layer);
    return l != nullptr ? std::string_view(l->name) : std::string_view();
}

std::span<const int> Tilemap::layer_tiles(int layer) const {
    const TileLayer* l = layer_ptr(layer);
    if (l == nullptr) return {};
    return { l->tiles.data(), l->tiles.size() };
}

bool Tilemap::set_layer_tiles(int layer, std::span<const int> tiles) {
    TileLayer* l = layer_ptr(layer);
    if (l == nullptr) return false;
    if (tiles.size() != l->tiles.size()) {
        log_error("tilemap: layer {} holds {} cells, was handed {}", layer, l->tiles.size(),
                  tiles.size());
        return false;
    }
    std::copy(tiles.begin(), tiles.end(), l->tiles.begin());
    return true;
}

// -------------------------------------------------------------------- cells

int Tilemap::tile(int layer, int x, int y) const {
    const TileLayer* l = layer_ptr(layer);
    if (l == nullptr || !in_bounds(x, y)) return empty_tile;
    return l->tiles[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)];
}

void Tilemap::set_tile(int layer, int x, int y, int id) {
    TileLayer* l = layer_ptr(layer);
    if (l == nullptr || !in_bounds(x, y)) return;
    l->tiles[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)] = id;
}

void Tilemap::fill(int layer, TileRange range, int id) {
    TileLayer* l = layer_ptr(layer);
    if (l == nullptr) return;

    const int x0 = std::max(range.x0, 0);
    const int y0 = std::max(range.y0, 0);
    const int x1 = std::min(range.x1, width_);
    const int y1 = std::min(range.y1, height_);

    for (int y = y0; y < y1; ++y) {
        int* row = l->tiles.data() + static_cast<size_t>(y) * static_cast<size_t>(width_);
        for (int x = x0; x < x1; ++x) row[x] = id;
    }
}

void Tilemap::clear_layer(int layer) {
    if (TileLayer* l = layer_ptr(layer)) {
        std::fill(l->tiles.begin(), l->tiles.end(), empty_tile);
    }
}

// ------------------------------------------------------------------ tileset

void Tilemap::ensure_info(int id) {
    if (id < 0) return;
    if (id >= max_tile_types) {
        log_error("tilemap: tile id {} is past the {} the tileset allows", id, max_tile_types);
        return;
    }

    const size_t wanted = static_cast<size_t>(id) + 1;
    const size_t had    = info_.size();
    if (wanted <= had) return;

    info_.resize(wanted);
    // Anything new draws as itself and is its own terrain. Doing this here
    // rather than at the reading end is what lets the draw loop treat the
    // table as the truth.
    for (size_t i = had; i < wanted; ++i) {
        info_[i].frame = static_cast<int>(i);
        info_[i].group = static_cast<int>(i);
    }
}

void Tilemap::set_tile_frame(int id, int atlas_index) {
    ensure_info(id);
    if (id < 0 || id >= static_cast<int>(info_.size())) return;
    info_[static_cast<size_t>(id)].frame = atlas_index;
}

int Tilemap::tile_frame(int id) const {
    if (id < 0 || id >= static_cast<int>(info_.size())) return id;
    return info_[static_cast<size_t>(id)].frame;
}

void Tilemap::set_tile_group(int id, int group) {
    ensure_info(id);
    if (id < 0 || id >= static_cast<int>(info_.size())) return;
    info_[static_cast<size_t>(id)].group = group;
}

int Tilemap::tile_group(int id) const {
    if (id < 0 || id >= static_cast<int>(info_.size())) return id;
    return info_[static_cast<size_t>(id)].group;
}

void Tilemap::set_autotile(int id, const Autotile& autotile_rule) {
    ensure_info(id);
    if (id < 0 || id >= static_cast<int>(info_.size())) return;
    info_[static_cast<size_t>(id)].autotiled = true;
    info_[static_cast<size_t>(id)].autotile  = autotile_rule;
}

void Tilemap::clear_autotile(int id) {
    if (id < 0 || id >= static_cast<int>(info_.size())) return;
    info_[static_cast<size_t>(id)].autotiled = false;
}

const Autotile* Tilemap::autotile(int id) const {
    if (id < 0 || id >= static_cast<int>(info_.size())) return nullptr;
    const TileInfo& info = info_[static_cast<size_t>(id)];
    return info.autotiled ? &info.autotile : nullptr;
}

std::uint8_t Tilemap::neighbour_mask(int layer, int x, int y, bool outside_matches) const {
    const TileLayer* l = layer_ptr(layer);
    if (l == nullptr) return 0;
    return neighbour_mask_of(*l, x, y, outside_matches);
}

std::uint8_t Tilemap::neighbour_mask_of(const TileLayer& l, int x, int y,
                                        bool outside_matches) const {
    const int here = tile_at_cell(l, x, y);
    if (here < 0) return 0;
    const int group = tile_group(here);

    // Off the map is not the same as empty. A cell beyond the edge takes
    // `outside_matches`, so a scrolling level does not draw a border round
    // itself and a single-screen one can.
    const auto same = [&](int cx, int cy) {
        if (!in_bounds(cx, cy)) return outside_matches;
        const int id = tile_at_cell(l, cx, cy);
        return id >= 0 && tile_group(id) == group;
    };

    std::uint8_t mask = 0;
    if (same(x - 1, y - 1)) mask |= neighbour_nw;
    if (same(x, y - 1)) mask |= neighbour_n;
    if (same(x + 1, y - 1)) mask |= neighbour_ne;
    if (same(x - 1, y)) mask |= neighbour_w;
    if (same(x + 1, y)) mask |= neighbour_e;
    if (same(x - 1, y + 1)) mask |= neighbour_sw;
    if (same(x, y + 1)) mask |= neighbour_s;
    if (same(x + 1, y + 1)) mask |= neighbour_se;
    return mask;
}

int Tilemap::tile_at_cell(const TileLayer& l, int x, int y) const {
    if (!in_bounds(x, y)) return empty_tile;
    return l.tiles[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)];
}

int Tilemap::frame_of_cell(const TileLayer& l, int x, int y) const {
    const int id = tile_at_cell(l, x, y);
    if (id < 0) return empty_tile;
    if (id >= static_cast<int>(info_.size())) return id;

    const TileInfo& info = info_[static_cast<size_t>(id)];
    if (!info.autotiled) return info.frame;
    return info.autotile.first_frame
         + autotile_index(neighbour_mask_of(l, x, y, info.autotile.outside_matches),
                          info.autotile.scheme);
}

int Tilemap::tile_frame_at(int layer, int x, int y) const {
    const TileLayer* l = layer_ptr(layer);
    if (l == nullptr) return empty_tile;
    return frame_of_cell(*l, x, y);
}

void Tilemap::set_solid(int id, bool is_solid) {
    ensure_info(id);
    if (id < 0 || id >= static_cast<int>(info_.size())) return;
    info_[static_cast<size_t>(id)].solid = is_solid;
}

bool Tilemap::solid(int id) const {
    if (id < 0 || id >= static_cast<int>(info_.size())) return false;
    return info_[static_cast<size_t>(id)].solid;
}

bool Tilemap::solid_at(int layer, int x, int y) const { return solid(tile(layer, x, y)); }

TileInfo Tilemap::tile_info(int id) const {
    if (id < 0 || id >= static_cast<int>(info_.size())) {
        // Built by assignment rather than as a brace list. It *was* a brace
        // list, `{ id, false }`, back when TileInfo had two fields — and adding
        // `group` between them silently gave an unregistered id a group of 0
        // instead of its own. -Wmissing-field-initializers caught that;
        // starting from the struct's own defaults is what stops the next field
        // doing it again.
        TileInfo unregistered;
        unregistered.frame = id;
        unregistered.group = id;
        return unregistered;
    }
    return info_[static_cast<size_t>(id)];
}

// ---------------------------------------------------------- where things are

Vec2 Tilemap::tile_corner(int x, int y) const {
    return { origin_.x + static_cast<float>(x) * tile_size_.x,
             origin_.y + static_cast<float>(y) * tile_size_.y };
}

Vec2 Tilemap::tile_centre(int x, int y) const {
    return { origin_.x + (static_cast<float>(x) + 0.5f) * tile_size_.x,
             origin_.y + (static_cast<float>(y) + 0.5f) * tile_size_.y };
}

TileCoord Tilemap::tile_at(Vec2 world) const {
    return tile_containing(origin_, tile_size_, world);
}

TileRange Tilemap::visible_range(Vec2 view_min, Vec2 view_max) const {
    return tile_range(origin_, tile_size_, width_, height_, view_min, view_max);
}

// ------------------------------------------------------------------ drawing

size_t Tilemap::draw_one(SpriteBatch& batch, const TextureAtlas& atlas, int layer, Vec2 view_min,
                         Vec2 view_max) const {
    const TileLayer* l = layer_ptr(layer);
    if (l == nullptr || !l->visible) return 0;

    const gfx::Texture2D* texture = atlas.texture();
    if (texture == nullptr) return 0;

    const TileRange range = tile_range(origin_, tile_size_, width_, height_, view_min, view_max);
    if (range.empty()) return 0;

    last_considered_ += static_cast<size_t>(range.count());

    size_t drawn = 0;
    for (int y = range.y0; y < range.y1; ++y) {
        const int* row = l->tiles.data() + static_cast<size_t>(y) * static_cast<size_t>(width_);

        for (int x = range.x0; x < range.x1; ++x) {
            const int id = row[x];
            if (id < 0) continue;

            // tile_centre() rather than the same arithmetic written out again.
            // The first draft hoisted the y half out of the inner loop and
            // saved nothing measurable, while giving the engine two copies of
            // one formula -- and a mutation that moved every drawn tile half a
            // cell escaped, because the tests check the copy that is not the
            // one doing the drawing. frame_of_cell() is here for the same
            // reason: it is exactly what tile_frame_at() answers, so a test
            // asking what a cell draws asks the renderer's own question.
            batch.draw({ .texture = texture,
                         .centre  = tile_centre(x, y),
                         .size    = tile_size_,
                         .uv_rect = atlas.uv(frame_of_cell(*l, x, y)),
                         .colour  = l->tint,
                         .layer   = l->sort_layer });
            ++drawn;
        }
    }

    last_drawn_ += drawn;
    return drawn;
}

size_t Tilemap::draw_layer(SpriteBatch& batch, const TextureAtlas& atlas, int layer,
                           Vec2 view_min, Vec2 view_max) const {
    last_drawn_      = 0;
    last_considered_ = 0;
    return draw_one(batch, atlas, layer, view_min, view_max);
}

size_t Tilemap::draw(SpriteBatch& batch, const TextureAtlas& atlas, Vec2 view_min,
                     Vec2 view_max) const {
    last_drawn_      = 0;
    last_considered_ = 0;

    // Layers go in one at a time, in the order they were added. **Nothing is
    // sorted here**, because the batch already sorts by `Sprite::layer` and
    // every tile of a layer carries that layer's `sort_layer` — so what draws
    // over what is decided there, once, for the map and everything else in the
    // frame together. Two layers sharing a `sort_layer` fall back to the order
    // they went in, which is the same rule the batch documents.
    size_t total = 0;
    for (int index = 0; index < static_cast<int>(layers_.size()); ++index) {
        total += draw_one(batch, atlas, index, view_min, view_max);
    }
    return total;
}

}  // namespace d1::render2d
