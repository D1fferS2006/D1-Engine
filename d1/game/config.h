// d1/game/config.h
//
// What it does: holds the handful of settings that survive a restart —
// resolution, volume, key bindings, whichever difficulty was chosen — and reads
// and writes them as a text file a person can open.
//
// Why it is separate from [`save_file.h`](save_file.h), which is the same
// format: **the format is shared and the policy is not**, and the policy is the
// whole reason this file exists.
//
//   - **A missing file is normal, not an error.** Every game has a first run.
//     `load()` on a path with nothing at it returns a config full of defaults
//     and logs nothing, where a missing *save* is a real failure a game has to
//     react to.
//
//   - **One bad line loses that line, not the file.** A config is hand-edited,
//     so it is going to be hand-broken; throwing away every setting a player
//     has because one line has a typo in it is not a defensible answer. A save
//     wants the opposite — half a world is worse than none — which is why
//     `SaveFile` has two parsers and this uses the lenient one.
//
//   - **A key this build does not understand is kept and written back.** Two
//     builds of a game share a config file, and the older one must not delete
//     the newer one's settings just by being run. The pairs are held as text
//     for exactly this reason.
//
//   - **Reading a setting declares it.** `get_float("audio", "volume", 0.8f)`
//     on a config that has never heard of it returns 0.8 *and records it*, so
//     the file written back lists every setting the game actually has rather
//     than only the ones somebody has changed. That is what makes a config file
//     worth opening: after one run it documents itself. It is also why the
//     getters are not const, and the one surprise in this file — `dirty()` says
//     when that has happened.
//
// How to use it:
//
//     Config cfg = Config::load(path);                    // missing is fine
//
//     float volume = cfg.get_float("audio", "volume", 0.8f);
//     bool  full   = cfg.get_bool("window", "fullscreen", false);
//
//     // ...and when the options screen changes something:
//     cfg.set_float("audio", "volume", 0.5f);
//     cfg.save();                                          // atomic
//
// How it connects: [`save_file.h`](save_file.h) is the format underneath, and
// everything in the note there about named values, text and round-tripping
// floats applies here unchanged. Nothing in this file opens a window or knows
// what a setting *means* — `AppDesc` is filled in from a config by the game,
// not by [`app.h`](app.h), because the engine owning a list of known settings
// is the engine deciding what a game has.

#pragma once

#include "d1/game/save_file.h"
#include "d1/math/vec.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace d1::game {

class Config {
public:
    Config() = default;

    // Reads the file if it is there. A path with nothing at it is a first run
    // and gives an empty config, silently. A file that is there but damaged
    // keeps every line that made sense and logs the ones that did not.
    static Config load(std::filesystem::path path);

    // Same, from text already in hand. The path is what save() will write to,
    // and may be empty for a config that is never written.
    static Config from_text(std::string_view text, std::filesystem::path path = {});

    // Writes every section and key back, atomically. Keys this build never
    // asked about are written out with the rest.
    bool save() const;
    bool save_as(const std::filesystem::path& path) const;

    const std::filesystem::path& path() const { return path_; }

    // ---- reading, which also declares -----------------------------------
    //
    // Each returns the stored value when there is one, and otherwise records
    // `fallback` under that section and key and returns it. See the note above
    // about why a getter writes.

    bool        get_bool(std::string_view section, std::string_view key, bool fallback);
    long long   get_int(std::string_view section, std::string_view key, long long fallback);
    float       get_float(std::string_view section, std::string_view key, float fallback);
    std::string get_string(std::string_view section, std::string_view key, std::string_view fallback);
    Vec2        get_vec2(std::string_view section, std::string_view key, Vec2 fallback);

    // ---- writing ---------------------------------------------------------

    void set_bool(std::string_view section, std::string_view key, bool value);
    void set_int(std::string_view section, std::string_view key, long long value);
    void set_float(std::string_view section, std::string_view key, float value);
    void set_string(std::string_view section, std::string_view key, std::string_view value);
    void set_vec2(std::string_view section, std::string_view key, Vec2 value);

    // ---- looking ---------------------------------------------------------

    bool has(std::string_view section, std::string_view key) const;

    // True when anything has been recorded or changed since the last load or
    // save — including by a getter declaring its default. A game that only
    // wants to write when something actually changed checks this.
    bool dirty() const { return dirty_; }

    // How many lines the file had that could not be used. 0 for a clean file
    // and for a first run.
    int bad_lines() const { return file_.bad_lines(); }

    // The parsed document, for a debug panel that wants to list everything.
    const SaveFile& document() const { return file_; }

    // A header comment written above the settings, so the file says what it is
    // and what wrote it. Empty writes no header.
    void set_header(std::string text) { header_ = std::move(text); }

private:
    // Finds the section, or appends one. Never returns null.
    Section& section_for(std::string_view name);

    // The raw text under a section and key, or nullptr.
    const std::string* raw(std::string_view section, std::string_view key) const;

    // Records `value` under section/key, replacing what was there.
    void put(std::string_view section, std::string_view key, std::string value);

    SaveFile              file_;
    std::filesystem::path path_;
    std::string           header_;
    bool                  dirty_ = false;
};

}  // namespace d1::game
