// d1/world/spatial.h
//
// What it does: answers "what is near here" and "what can the camera see"
// without looking at everything in the world.
//
// The world is chopped into cubes of a fixed size, and each entity is filed
// under the cubes its bounds overlap. A query works out which cubes it touches
// and looks only in those. Nothing else is ever examined.
//
//     SpatialGrid grid(25.0f);                 // cells 25 units across
//     grid.insert(rock, rock_bounds);
//
//     std::vector<EntityId> found;
//     grid.query(AABB{ ... }, found);          // what is in this box
//     grid.query(Sphere{ here, 10.0f }, found);// what is within 10 metres
//     grid.query(camera.frustum(), found);     // what the camera might see
//
// **Cells are stored in a hash, not an array**, so only the cubes that actually
// contain something exist. The world therefore needs no declared size and no
// declared origin — a 100 km world costs the same as a 100 m one, and empty
// space costs nothing at all. The dense-array version of this was measured
// first and took **1564 ms to build** a case the hash builds in **10 ms**,
// because it allocated a cell for every cubic gap in a world that was almost
// entirely gap.
//
// ---------------------------------------------------------------------------
// **Choosing the cell size is the only decision here, and it matters more than
// anything else in this file.**
//
// A query visits every cell it overlaps, whether or not anything is in it. So
// the cost is set by how the cell compares to the QUERY, not by how it compares
// to the world or the objects. Measured, 200k entities in a 100 km world, all
// with a 500-unit query:
//
//     cell 1000  (query spans 1 cell)      828x faster than checking everything
//     cell  500  (query spans 2)           323x
//     cell  250  (query spans 4)            80x
//     cell  125  (query spans 8)            16x
//     cell   60  (query spans 17)            2x
//     cell   10  (query spans 100)          85x SLOWER  <-- a million cells
//
// Each halving of the cell multiplies the cells per query by eight. **Pick a
// cell about the size of a typical query** and the structure is worth hundreds
// of times its cost; pick one much smaller and it eventually becomes slower
// than not having it. If a game makes queries of wildly different sizes, use
// two grids rather than one compromise.
// ---------------------------------------------------------------------------
//
// **An octree is deliberately not here yet.** It was planned, and the numbers
// above are why it was not written: a hash grid with a sensible cell already
// beats brute force by two to three orders of magnitude on every realistic
// distribution that was tried — even the clustered, mostly-empty world an
// octree is supposed to be for. A tree earns its place when one set of objects
// must serve queries of very different sizes, which nothing in the engine does
// yet. Written when a profile asks for it, not before.

#pragma once

#include "d1/math/intersect.h"
#include "d1/math/shapes.h"
#include "d1/world/entity.h"

#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace d1 {

// Which cube of space something is in. Integers, so they are exact and can be
// negative — there is no origin to be relative to.
struct CellCoord {
    int32_t x = 0, y = 0, z = 0;
    friend bool operator==(CellCoord, CellCoord) = default;
};

// Three large odd primes, combined with multiply-and-xor. Adding them instead
// makes neighbouring cells collide in rows, which is the worst possible
// pattern here: neighbours are exactly what a query looks at together.
struct CellCoordHash {
    size_t operator()(CellCoord c) const {
        uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(c.x)) * 73856093ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(c.y)) * 19349663ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(c.z)) * 83492791ULL;
        return static_cast<size_t>(h);
    }
};

class SpatialGrid {
public:
    explicit SpatialGrid(float cell_size = 16.0f)
        : cell_(cell_size > 0.0f ? cell_size : 16.0f) {}

    float  cell_size() const { return cell_; }
    size_t size() const { return entries_.size(); }
    bool   empty() const { return entries_.empty(); }
    size_t occupied_cells() const { return cells_.size(); }

    // Everything comes out and goes back in, because every entity's cells are
    // decided by the cell size.
    void set_cell_size(float cell_size) {
        if (cell_size <= 0.0f || cell_size == cell_) return;

        std::vector<Entry> kept;
        kept.reserve(entries_.size());
        for (const auto& [index, entry] : entries_) kept.push_back(entry);

        clear();
        cell_ = cell_size;
        for (const Entry& e : kept) insert(e.id, e.bounds);
    }

    void clear() {
        cells_.clear();
        entries_.clear();
    }

    // Files an entity under every cell its bounds touch. Inserting one that is
    // already in overwrites it, so this doubles as "it moved".
    void insert(EntityId entity, const AABB& bounds) {
        if (!entity.valid()) return;
        remove(entity);

        const CellCoord lo = cell_of(bounds.min);
        const CellCoord hi = cell_of(bounds.max);
        for (int32_t z = lo.z; z <= hi.z; ++z) {
            for (int32_t y = lo.y; y <= hi.y; ++y) {
                for (int32_t x = lo.x; x <= hi.x; ++x) {
                    cells_[CellCoord{ x, y, z }].push_back(entity);
                }
            }
        }
        entries_[entity.index] = Entry{ entity, bounds };
    }

    // A point is a box with no size. Use this for anything small enough that
    // its own extent does not matter.
    void insert(EntityId entity, Vec3 position) {
        insert(entity, AABB{ position, position });
    }

    bool remove(EntityId entity) {
        auto found = entries_.find(entity.index);
        if (found == entries_.end()) return false;

        // Its cells are recomputed from the bounds it was filed with, rather
        // than remembered per entity. The bounds cannot have changed, because
        // changing them goes through insert(), which removes first.
        const Entry& entry = found->second;
        const CellCoord lo = cell_of(entry.bounds.min);
        const CellCoord hi = cell_of(entry.bounds.max);
        for (int32_t z = lo.z; z <= hi.z; ++z) {
            for (int32_t y = lo.y; y <= hi.y; ++y) {
                for (int32_t x = lo.x; x <= hi.x; ++x) {
                    auto cell = cells_.find(CellCoord{ x, y, z });
                    if (cell == cells_.end()) continue;

                    std::vector<EntityId>& list = cell->second;
                    for (size_t i = 0; i < list.size(); ++i) {
                        if (list[i] == entry.id) {
                            list[i] = list.back();
                            list.pop_back();
                            break;
                        }
                    }
                    if (list.empty()) cells_.erase(cell);   // keep empty space free
                }
            }
        }
        entries_.erase(found);
        return true;
    }

    bool contains(EntityId entity) const {
        auto found = entries_.find(entity.index);
        return found != entries_.end() && found->second.id == entity;
    }

    // The bounds an entity was filed with, or nullptr.
    const AABB* bounds_of(EntityId entity) const {
        auto found = entries_.find(entity.index);
        if (found == entries_.end() || !(found->second.id == entity)) return nullptr;
        return &found->second.bounds;
    }

    // ---- queries. Each clears `out` first and appends the answer ----
    //
    // An entity spanning several cells would be reported once per cell it
    // shares with the query, so each result is checked against `seen_` before
    // it goes in. That is what makes a query return a set rather than a bag.

    void query(const AABB& box, std::vector<EntityId>& out) const {
        out.clear();
        begin_query();
        visit_cells(box, [&](const std::vector<EntityId>& list) {
            for (EntityId id : list) {
                if (!first_time(id)) continue;
                const AABB* bounds = bounds_of(id);
                if (bounds != nullptr && overlaps(*bounds, box)) out.push_back(id);
            }
        });
    }

    void query(const Sphere& sphere, std::vector<EntityId>& out) const {
        const Vec3 radius{ sphere.radius, sphere.radius, sphere.radius };
        const AABB around{ sphere.center - radius, sphere.center + radius };

        out.clear();
        begin_query();
        visit_cells(around, [&](const std::vector<EntityId>& list) {
            for (EntityId id : list) {
                if (!first_time(id)) continue;
                const AABB* bounds = bounds_of(id);
                if (bounds != nullptr && overlaps(*bounds, sphere)) out.push_back(id);
            }
        });
    }

    // Everything the camera might see. The cells are walked over the frustum's
    // own bounding box, and each cell is tested against the frustum before its
    // contents are — so a cell in the box but outside the cone costs one plane
    // test rather than one test per entity in it.
    void query(const Frustum& frustum, const AABB& world_bounds,
               std::vector<EntityId>& out) const {
        out.clear();
        begin_query();

        auto consider = [&](const CellCoord& coord, const std::vector<EntityId>& list) {
            if (!overlaps(frustum, bounds_of_cell(coord))) return;
            for (EntityId id : list) {
                if (!first_time(id)) continue;
                const AABB* bounds = bounds_of(id);
                if (bounds != nullptr && overlaps(frustum, *bounds)) out.push_back(id);
            }
        };

        // Two ways to reach the cells, and the cheap one depends on the cell
        // size. Walking the box means looking up every cell position in it,
        // empty or not; walking the map means visiting only cells that exist,
        // but all of them. Whichever is the smaller number wins.
        //
        // This is not a micro-optimisation. `10_spatial` at cell 3 spans 227
        // cells per axis, which is 11.7 MILLION lookups to find 13,565 occupied
        // cells -- four frames per second. The choice below is the difference
        // between that and a frame you would not notice.
        if (cells_spanned(world_bounds) <= cells_.size()) {
            const CellCoord lo = cell_of(world_bounds.min);
            const CellCoord hi = cell_of(world_bounds.max);
            for (int32_t z = lo.z; z <= hi.z; ++z) {
                for (int32_t y = lo.y; y <= hi.y; ++y) {
                    for (int32_t x = lo.x; x <= hi.x; ++x) {
                        const CellCoord coord{ x, y, z };
                        auto cell = cells_.find(coord);
                        if (cell != cells_.end()) consider(coord, cell->second);
                    }
                }
            }
        } else {
            for (const auto& [coord, list] : cells_) consider(coord, list);
        }
    }

    // How many cells a box would visit. Worth asking before a query that might
    // be far larger than the cell — see the table at the top of this file.
    size_t cells_spanned(const AABB& box) const {
        const CellCoord lo = cell_of(box.min);
        const CellCoord hi = cell_of(box.max);
        const size_t nx = static_cast<size_t>(hi.x - lo.x + 1);
        const size_t ny = static_cast<size_t>(hi.y - lo.y + 1);
        const size_t nz = static_cast<size_t>(hi.z - lo.z + 1);
        return nx * ny * nz;
    }

    CellCoord cell_of(Vec3 position) const {
        return CellCoord{ static_cast<int32_t>(std::floor(position.x / cell_)),
                          static_cast<int32_t>(std::floor(position.y / cell_)),
                          static_cast<int32_t>(std::floor(position.z / cell_)) };
    }

    AABB bounds_of_cell(CellCoord coord) const {
        const Vec3 min{ static_cast<float>(coord.x) * cell_, static_cast<float>(coord.y) * cell_,
                        static_cast<float>(coord.z) * cell_ };
        return AABB{ min, min + Vec3{ cell_, cell_, cell_ } };
    }

private:
    struct Entry {
        EntityId id;
        AABB     bounds;
    };

    template <typename Fn>
    void visit_cells(const AABB& box, Fn&& fn) const {
        const CellCoord lo = cell_of(box.min);
        const CellCoord hi = cell_of(box.max);
        for (int32_t z = lo.z; z <= hi.z; ++z) {
            for (int32_t y = lo.y; y <= hi.y; ++y) {
                for (int32_t x = lo.x; x <= hi.x; ++x) {
                    auto cell = cells_.find(CellCoord{ x, y, z });
                    if (cell != cells_.end()) fn(cell->second);
                }
            }
        }
    }

    // De-duplication without allocating a set per query: a stamp per entity
    // slot, compared against a counter that goes up once per query. No clearing
    // between queries, which is the whole point.
    void begin_query() const { ++query_stamp_; }

    bool first_time(EntityId id) const {
        if (id.index >= seen_.size()) seen_.resize(static_cast<size_t>(id.index) + 1, 0);
        if (seen_[id.index] == query_stamp_) return false;
        seen_[id.index] = query_stamp_;
        return true;
    }

    float cell_ = 16.0f;
    std::unordered_map<CellCoord, std::vector<EntityId>, CellCoordHash> cells_;
    std::unordered_map<uint32_t, Entry>                                 entries_;

    // Mutable because de-duplicating is bookkeeping, not a change to what the
    // grid holds — a const query still has to do it.
    mutable std::vector<uint64_t> seen_;
    mutable uint64_t              query_stamp_ = 0;
};

}  // namespace d1
