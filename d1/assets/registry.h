// d1/assets/registry.h
//
// What it does: loads a thing once, hands out a handle to it, counts who is
// holding it, and rebuilds it when the file on disk changes.
//
// Why it exists: every system below this one already knows how to load itself
// — a `Shader` takes two paths, a `Font` takes one, a `Sound` takes one, an
// [Image](image.h) decodes bytes. What none of them knows is whether somebody
// else has already done it. Two levels sharing a tile sheet decode it twice,
// and a 512x512 PNG costs **5.8 ms** to decode — 35% of a frame at 60 fps —
// so the second decode is a third of a frame spent arriving at a copy of what
// was already in memory. That is what "load once" is worth, and it is the
// whole reason this exists.
//
// **A handle rather than a pointer, for a reason hot reload forces.** Reloading
// is replacing the thing behind a name, so every pointer handed out before a
// reload points at the old one. A handle is an index and a generation, exactly
// as [SlotMap](../core/slot_map.h) does it — and that is what it is built on,
// rather than a second copy of the same idea. Looking one up costs **1.9 ns**
// against **28.6 ns** for a lookup by path string, so the split is: name it by
// path once when you load it, pass the handle around afterwards.
//
// **A reload keeps the handle.** This is the decision the rest of the design
// hangs off, and it is worth being exact about, because the obvious
// alternative — issue a new handle so holders are forced to notice — is
// backwards. Hot reload exists so that saving a file changes what is on screen
// without anything else being told. Bumping the generation would make every
// holder in the program go stale at once, which is the behaviour for an asset
// that is *gone*, not one that changed. So:
//
//   - **the generation answers "is it gone"** — it moves on release, and a
//     handle to a released asset cleanly reports nothing rather than reading
//     freed memory;
//   - **the revision answers "has it changed"** — it counts up on every
//     successful reload, for the few holders that cached something derived
//     from the contents. A `TextureAtlas` is the real case: it is built from a
//     width and a height, so a texture that reloads at a different size leaves
//     every uv it computed wrong, and nothing else would say so.
//
// **A reload that fails changes nothing.** The old value stays and a warning is
// logged. This is not politeness: an editor saving a file is, for a
// millisecond or two, a half-written file on disk, and the watch can fire in
// exactly that window. A registry that dropped the asset on a failed decode
// would blank the screen at random on every save. `gfx::Shader` already works
// this way for the same reason, and this is the same rule one level up.
//
// **An asset is watched by the files it actually read**, which is the rule that
// dissolved the one thing this step expected to be a special case. A shader
// looked like it would need its own reload path because it has to recompile
// and relink — but that is not what makes it different. What makes it
// different is that it is **two files**, `.vert` and `.frag`, behind one name.
// So the load function is handed a list to append to, and it reports every
// file it opened; a shader appends two, an image appends one, and a glTF model
// will append itself and its textures. One mechanism, no branch on type.
//
// Every watch is polled before anything is rebuilt, rather than stopping at
// the first one that fired — see reload_changed() for why that is not an
// optimisation to make.
//
// How to use it:
//
//     Registry<Image> images([](const std::filesystem::path& file,
//                              std::vector<std::filesystem::path>& reads) {
//         reads.push_back(file);
//         return Image::from_file(file);
//     });
//
//     Asset<Image> hero = images.load("textures/hero.png");
//     if (const Image* img = images.get(hero)) { /* ... */ }
//     images.reload_changed();     // once a frame
//     images.release(hero);        // when the level ends
//
// Most games never write that load function: [library.h](library.h) has one
// registry per asset type already wired up, including the two that cannot be
// wired up safely without being told about the audio device.
//
// **load() is a load-time call.** A key that fails to load is not remembered,
// so calling it every frame for a file that is not there reads the disk every
// frame. Load once, keep the handle.
//
// How it connects: [SlotMap](../core/slot_map.h) is the storage and the source
// of the generation. [FileWatch](../platform/file_watch.h) is the noticing,
// four timestamp reads a second per file. `core/file.h`'s asset_path() turns a
// key into a path, so keys are written the way every other path in the engine
// is written — "textures/hero.png", relative to the asset root.

#pragma once

#include "d1/core/assert.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/slot_map.h"
#include "d1/platform/file_watch.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace d1::assets {

// A handle with a type on it. The type is the whole point: a Handle to a
// texture and a Handle to a sound are the same two integers, and passing one
// where the other belongs is a mistake the compiler should be making, not the
// renderer.
template <typename T>
struct Asset {
    Handle handle{};

    bool valid() const { return handle.valid(); }
    friend bool operator==(Asset, Asset) = default;
};

// What a registry knows about one asset besides its value.
struct AssetInfo {
    std::string_view key;               // as it was loaded, normalised
    int              refs     = 0;      // how many load() calls are outstanding
    std::uint32_t    revision = 0;      // 1 when first loaded, +1 per reload
    int              watched  = 0;      // how many files a change would be noticed on
};

template <typename T>
class Registry {
public:
    // Builds the asset from a path, and appends every file it read to `reads`.
    // Returning nothing means it did not work: on a first load the handle comes
    // back invalid, and on a reload the previous value is kept.
    //
    // A loader that appends nothing gets the key's own path watched, which is
    // right for the single-file case and is why most loaders are one line.
    using LoadFn = std::function<std::optional<T>(const std::filesystem::path& file,
                                                  std::vector<std::filesystem::path>& reads)>;

    // Called on a value that is about to stop being the live one — replaced by
    // a reload, or released by its last holder — while it is still alive.
    //
    // This is not a destructor hook for tidiness. `audio::Sound` says in its
    // own header that it must outlive every voice playing it, and the mixer
    // holds a plain pointer into its samples, so replacing one under a playing
    // voice is a read of freed memory on the audio thread. The retire function
    // is where `AudioDevice::stop_sound()` goes, and it is the reason a sound
    // registry needs a device to be safe. See library.h.
    using RetireFn = std::function<void(T&)>;

    Registry() = default;
    explicit Registry(LoadFn load, RetireFn retire = {})
        : load_(std::move(load)), retire_(std::move(retire)) {}

    void set_loader(LoadFn load) { load_ = std::move(load); }
    void set_retire(RetireFn retire) { retire_ = std::move(retire); }
    bool has_loader() const { return static_cast<bool>(load_); }

    // How often a watched file's timestamp is read. The default matches
    // FileWatch's own: four times a second, which is below noticing and far
    // below costing anything. Zero checks on every call, which is what a test
    // wants so that it does not have to sleep.
    void   set_poll_interval(double seconds) { poll_interval_ = seconds; }
    double poll_interval() const { return poll_interval_; }

    // ------------------------------------------------------------- loading

    // The one to call. An already-loaded key hands back the same handle and
    // counts one more holder; a new one is built, watched and counted.
    Asset<T> load(std::string_view key) {
        const std::string name = normalise(key);

        if (const auto it = by_key_.find(name); it != by_key_.end()) {
            Slot* slot = slots_.get(it->second);
            // The key table and the storage are only ever changed together,
            // in this file, so a key that is present names a slot that is.
            D1_CHECK(slot != nullptr, "asset \"{}\" is in the key table but not in storage", name);
            ++slot->refs;
            return Asset<T>{ it->second };
        }

        if (!load_) {
            log_error("assets: no loader is set, so \"{}\" cannot be loaded", name);
            return {};
        }

        std::filesystem::path              file = asset_path(name);
        std::vector<std::filesystem::path> reads;
        std::optional<T>                   value = load_(file, reads);
        if (!value) return {};  // the loader has already said why

        Slot slot;
        slot.value    = std::move(*value);
        slot.key      = name;
        slot.file     = std::move(file);
        slot.refs     = 1;
        slot.revision = 1;
        slot.watches  = watches_for(reads, slot.file);

        const Handle handle = slots_.insert(std::move(slot));
        by_key_.emplace(name, handle);
        return Asset<T>{ handle };
    }

    // For an asset built rather than loaded — a generated texture, a sound
    // synthesised in code, anything a test makes. Nothing is watched, because
    // there is no file to watch. A key that is already here is replaced in
    // place: same handle, retired old value, one more revision.
    Asset<T> insert(std::string_view key, T value) {
        const std::string name = normalise(key);

        if (const auto it = by_key_.find(name); it != by_key_.end()) {
            Slot* slot = slots_.get(it->second);
            D1_CHECK(slot != nullptr, "asset \"{}\" is in the key table but not in storage", name);
            if (retire_) retire_(slot->value);
            slot->value = std::move(value);
            slot->watches.clear();
            ++slot->revision;
            return Asset<T>{ it->second };
        }

        Slot slot;
        slot.value    = std::move(value);
        slot.key      = name;
        slot.refs     = 1;
        slot.revision = 1;

        const Handle handle = slots_.insert(std::move(slot));
        by_key_.emplace(name, handle);
        return Asset<T>{ handle };
    }

    // The handle for a key that is already loaded, without counting a holder
    // and without touching the disk. Invalid when it is not here.
    Asset<T> find(std::string_view key) const {
        const auto it = by_key_.find(normalise(key));
        return it == by_key_.end() ? Asset<T>{} : Asset<T>{ it->second };
    }

    bool contains(std::string_view key) const { return find(key).valid(); }

    // ------------------------------------------------------------- holding

    // One more holder of an asset already in hand. The pair to release() for
    // code that copies a handle rather than loading it again.
    void retain(Asset<T> asset) {
        if (Slot* slot = slots_.get(asset.handle)) ++slot->refs;
    }

    // One fewer. At zero the value is retired and freed, and every handle to
    // it goes stale — which is the case the generation exists for. Releasing
    // an asset that is not here, or releasing one twice, does nothing.
    void release(Asset<T> asset) {
        Slot* slot = slots_.get(asset.handle);
        if (!slot) return;

        // Not `if (refs > 0) --refs`. That guard cannot fire: load() and
        // insert() both start a slot at one holder, and the lines below remove
        // the slot at zero, so no live slot is ever reachable with a count of
        // zero. A mutation deleting it changed nothing at all, which is what an
        // unfalsifiable guard looks like from the outside — so it is an assert,
        // which says the same thing and can actually be wrong.
        D1_ASSERT(slot->refs > 0, "asset \"{}\" is held {} times", slot->key, slot->refs);
        --slot->refs;
        if (slot->refs > 0) return;

        if (retire_) retire_(slot->value);
        by_key_.erase(slot->key);
        slots_.remove(asset.handle);
    }

    // ------------------------------------------------------------- reading

    T*       get(Asset<T> asset) { Slot* s = slots_.get(asset.handle); return s ? &s->value : nullptr; }
    const T* get(Asset<T> asset) const {
        const Slot* s = slots_.get(asset.handle);
        return s ? &s->value : nullptr;
    }

    AssetInfo info(Asset<T> asset) const {
        const Slot* slot = slots_.get(asset.handle);
        if (!slot) return {};
        return AssetInfo{ slot->key, slot->refs, slot->revision,
                          static_cast<int>(slot->watches.size()) };
    }

    // 1 the first time it loaded, one more on every successful reload, 0 for a
    // handle that is not here. What a holder compares against to find out that
    // something it derived from the contents is now wrong.
    std::uint32_t revision(Asset<T> asset) const { return info(asset).revision; }
    int           ref_count(Asset<T> asset) const { return info(asset).refs; }

    std::size_t size() const { return slots_.size(); }
    bool        empty() const { return slots_.empty(); }

    // Visits every live asset as fn(Asset<T>). Pair it with info() and get().
    template <typename Fn>
    void for_each(Fn&& fn) const {
        slots_.for_each([&](Handle handle, const Slot&) { fn(Asset<T>{ handle }); });
    }

    // ------------------------------------------------------------ reloading

    // The one to call once a frame. Returns how many assets were rebuilt,
    // which is almost always zero and is worth logging when it is not.
    int reload_changed() {
        int reloaded = 0;
        slots_.for_each([&](Handle, Slot& slot) {
            // Every watch is polled, and the loop does not stop at the first
            // one that fired.
            //
            // The reason is narrower than it first looks, and mutation testing
            // is what corrected it: a *successful* rebuild replaces every watch
            // anyway, so stopping early would be invisible there. A rebuild
            // that **fails** keeps its watches — that is the whole point of
            // failing quietly — and then the file whose timestamp was never
            // read reports the same save again on the next poll, and the
            // rebuild is attempted once per file instead of once. One press of
            // Ctrl-S on a shader that does not compile should print its errors
            // once, not twice.
            bool any = false;
            for (FileWatch& watch : slot.watches) {
                if (watch.changed()) any = true;
            }
            if (any && rebuild(slot)) ++reloaded;
        });
        return reloaded;
    }

    // Rebuilds one asset whether or not its files changed. For a reload
    // command in the console, and for the case where something the loader
    // depends on changed rather than the file.
    bool reload(Asset<T> asset) {
        Slot* slot = slots_.get(asset.handle);
        return slot && rebuild(*slot);
    }

    // Retires and frees everything, whatever its reference count. What a level
    // teardown calls, and what the destructor does not — an ordinary
    // destruction frees the values without retiring them, so a registry of
    // sounds is cleared before the device it was told about goes away.
    void clear() {
        if (retire_) {
            slots_.for_each([&](Handle, Slot& slot) { retire_(slot.value); });
        }
        slots_.clear();
        by_key_.clear();
    }

private:
    struct Slot {
        T                      value{};
        std::string            key;
        std::filesystem::path  file;
        std::vector<FileWatch> watches;
        int                    refs     = 0;
        std::uint32_t          revision = 0;
    };

    // "./textures/../textures/hero.png" and "textures/hero.png" are the same
    // file, and a registry that believed otherwise would decode it twice and
    // hot-reload only one of the two. Lexical only: it touches no disk, which
    // is what keeps load() cheap enough to call in a loop over a level's
    // manifest.
    static std::string normalise(std::string_view key) {
        return std::filesystem::path(key).lexically_normal().generic_string();
    }

    std::vector<FileWatch> watches_for(const std::vector<std::filesystem::path>& reads,
                                       const std::filesystem::path&              fallback) const {
        std::vector<FileWatch> watches;
        if (reads.empty()) {
            watches.emplace_back(fallback, poll_interval_);
            return watches;
        }
        watches.reserve(reads.size());
        for (const std::filesystem::path& read : reads) {
            watches.emplace_back(read, poll_interval_);
        }
        return watches;
    }

    bool rebuild(Slot& slot) {
        if (!load_) return false;

        std::vector<std::filesystem::path> reads;
        std::optional<T>                   value = load_(slot.file, reads);
        if (!value) {
            // Build first, retire second. A failed build that had already
            // stopped the old sound would leave the game silent for the sake
            // of a file that was mid-save.
            log_warn("assets: \"{}\" changed but would not load; keeping the previous one",
                     slot.key);
            return false;
        }

        if (retire_) retire_(slot.value);
        slot.value   = std::move(*value);
        slot.watches = watches_for(reads, slot.file);
        ++slot.revision;
        return true;
    }

    SlotMap<Slot>                            slots_;
    std::unordered_map<std::string, Handle>  by_key_;
    LoadFn                                   load_;
    RetireFn                                 retire_;
    double                                   poll_interval_ = 0.25;
};

}  // namespace d1::assets
