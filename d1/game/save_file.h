// d1/game/save_file.h
//
// What it does: writes named values to a text file and reads them back —
// `key = value` lines under `[section]` headers. It is the format under both a
// save file and a config file.
//
// Why it exists in this shape, and every part of it was measured rather than
// argued (step 20b):
//
// **Named, not positional, and that is the decision the rest hangs off.** The
// question a save format actually has to answer is not "text or binary" — it is
// what happens when the game changes, because that is what development *is*. A
// positional format read a file written before one field was added and produced
// a *plausible* coordinate (-34733.625) before noticing it had run off the end:
// believable garbage, which is the worst failure available. A named format
// reads every old field exactly, lets the new one take its default, and does
// not care what order the fields were written in.
//
// **Text, because the correctness argument for binary turned out to be
// false.** A float written with the shortest round-trip spelling and read back
// with from_chars was exact for **all 2,000,000 values tried**, random bit
// patterns and world coordinates alike, including -0, inf, nan, denormals and
// FLT_MAX. The spellings reached for first are the ones that lose: "%.6g" is
// wrong 96.7% of the time and "%.2f" 55.9%. Text is also the most tolerant of a
// damaged file — over 2,000 single-byte flips it read the wrong number of
// records 23 times, against 202 for positional binary and 485 for named binary,
// because a flipped digit is a wrong number while a flipped length byte
// desynchronises everything after it.
//
// **And no second dependency.** `nlohmann/json` and `toml++` were both named in
// the dependency plan for this step and both are declined. What a game
// needs is `key = value` under a header, which is the part of TOML it would use
// and approximately none of the rest — the same reasoning that hand-wrote WAV
// at step 18 and declined doctest at step 3a.
//
// **The writer uses to_chars, not std::format, and that is worth 3x.** Writing
// 800,000 float fields: 126.2 ms through `s += std::format(...)`, 42.8 ms
// through to_chars into a buffer, for byte-identical output. Third spelling
// measured and rejected: `std::format_to(back_inserter(s), ...)` is *slower*
// than building a temporary string, 144.3 ms, which is the opposite of the
// usual advice.
//
// What it costs, so a game can decide when it stops being free: a 1,000-record
// save is 0.4 ms to write and 0.26 ms to read; 10,000 is about 4 ms and 2.6 ms;
// 100,000 is 42 ms, which is a visible hitch and the point at which a save
// wants to not be on the frame thread.
//
// How to use it — writing:
//
//     SaveWriter w;
//     w.comment("d1 save file");
//     w.begin("player");
//     w.set("position", player.pos);
//     w.set("health", player.health);
//     for (const Enemy& e : enemies) {
//         w.begin("enemy");                 // sections may repeat
//         w.set("position", e.pos);
//     }
//     w.write(path);                        // atomic; see core/file.h
//
// ...and reading, where every get takes the value to use when the key is not
// there, because a key that is not there is the normal case rather than an
// error:
//
//     std::optional<SaveFile> save = SaveFile::from_file(path);
//     if (!save) return;                    // no file, or not a save file
//     if (const Section* p = save->find("player")) {
//         player.pos    = p->get_vec2("position", {});
//         player.health = p->get_float("health", 100.0f);
//     }
//     for (const Section& s : save->sections())
//         if (s.name() == "enemy") spawn(s.get_vec2("position", {}));
//
// How it connects: [`core/file.h`](../core/file.h) reads and writes the bytes,
// including the atomic write this uses. [`config.h`](config.h) is the same
// format with a different policy on top, for settings rather than game state.
// Nothing here opens a window, includes OpenGL, or knows what an entity is —
// **the engine supplies the writing and the reading and saves nothing by
// itself**, which is the cheap answer to "where does engine state stop and game
// state start" and the same division [`assets/Registry`](../assets/registry.h)
// already makes: it owns files and has no opinion about what is inside one.

#pragma once

#include "d1/math/vec.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d1::game {

// One `key = value` line, exactly as it appeared. Kept as text because a
// config has to write back keys it did not understand — see config.h.
struct KeyValue {
    std::string key;
    std::string value;   // already unescaped; see the note on strings below
};

// ---------------------------------------------------------------- sections

// One `[name]` header and the lines under it. Sections may repeat: a save with
// two hundred enemies has two hundred `[enemy]` sections, and they are kept in
// the order they were read.
//
// Every get takes a fallback, used when the key is missing **or** when its
// value does not parse as the type asked for. The two are not the same event
// and are not treated the same: a missing key is silent, because a save written
// by an older build legitimately has no entry for a field added since, and that
// is precisely the case named formats exist to survive. A key that is present
// and malformed is a damaged or hand-broken file, so it logs a warning and then
// also falls back.
class Section {
public:
    Section() = default;
    explicit Section(std::string name) : name_(std::move(name)) {}

    std::string_view name() const { return name_; }

    bool has(std::string_view key) const { return find(key) != nullptr; }

    bool        get_bool(std::string_view key, bool fallback = false) const;
    long long   get_int(std::string_view key, long long fallback = 0) const;
    float       get_float(std::string_view key, float fallback = 0.0f) const;
    double      get_double(std::string_view key, double fallback = 0.0) const;
    std::string get_string(std::string_view key, std::string_view fallback = {}) const;
    Vec2        get_vec2(std::string_view key, Vec2 fallback = {}) const;
    Vec3        get_vec3(std::string_view key, Vec3 fallback = {}) const;

    // Every line in this section, in file order. For a config writing back what
    // it did not understand, and for a debug panel listing what a save holds.
    std::span<const KeyValue> pairs() const { return pairs_; }

    // Used by the parser and by Config; a game normally only reads.
    void add(std::string key, std::string value);

private:
    const std::string* find(std::string_view key) const;

    std::string           name_;
    std::vector<KeyValue> pairs_;

    friend class SaveFile;
    friend class Config;
};

// ------------------------------------------------------------------ a file

class SaveFile {
public:
    // Parses the text, refusing the whole file at the first line that is
    // neither blank, a comment, a `[section]` nor a `key = value`. A file with
    // unknown keys, unknown sections or values of the wrong type parses fine,
    // by design: that is what lets a save survive the game it belongs to
    // changing.
    //
    // **All or nothing, because this is the save-file policy.** Half a loaded
    // world is worse than a refused one — the player would be put back into a
    // game missing whatever came after the damaged line, with nothing saying
    // so. A config wants the opposite and gets it below.
    static std::optional<SaveFile> from_text(std::string_view text);

    // The same, reading the file first. Returns nothing when the file cannot be
    // read; the reason is logged by core/file.h.
    static std::optional<SaveFile> from_file(const std::filesystem::path& path);

    // Parses as much as it can: a line that does not make sense is logged,
    // counted and skipped, and everything else is kept. **This is the config
    // policy**, and it exists because a config file is hand-edited — throwing
    // away every setting a player has because one line has a typo in it is not
    // a defensible answer, while losing that one line is.
    static SaveFile from_text_lenient(std::string_view text);

    // How many lines from_text_lenient() could not use. Always 0 after
    // from_text(), which refuses rather than skipping.
    int bad_lines() const { return bad_lines_; }

    std::span<const Section> sections() const { return sections_; }
    std::size_t              section_count() const { return sections_.size(); }

    // The first section with this name, or nullptr. What a config wants, and
    // what a save wants for the sections there is only one of.
    const Section* find(std::string_view name) const;

    // How many sections carry this name. A save iterating `[enemy]` sections
    // can size its vector before the walk.
    std::size_t count(std::string_view name) const;

    // Lines before the first `[section]` header land here, under the empty
    // name, so a file may open with plain `version = 3` and need no header.
    const Section& preamble() const { return preamble_; }

    // Appends an empty section and hands it back to be filled. Used by the
    // parser, and by anything building a document in memory rather than from a
    // file. Invalidates every pointer previously returned by find() or
    // sections(), the way push_back on any vector does.
    Section& add_section(std::string name);

private:
    std::vector<Section> sections_;
    Section              preamble_;
    int                  bad_lines_ = 0;

    friend class Config;
};

// ---------------------------------------------------------------- writing

class SaveWriter {
public:
    SaveWriter() = default;

    // Starts a new `[name]` section. Everything set after this lands in it.
    // Sections may repeat; nothing is looked up by name while writing.
    void begin(std::string_view section);

    // A `#` line. For the header of a config a human is going to open, and for
    // saying what a section is. Comments are not read back — a comment is for
    // the person reading the file, and anything the program needs to know is a
    // key.
    void comment(std::string_view text);

    // A blank line, for a config that wants its sections apart.
    void blank();

    void set(std::string_view key, bool value);
    void set(std::string_view key, long long value);
    void set(std::string_view key, int value) { set(key, static_cast<long long>(value)); }
    void set(std::string_view key, float value);
    void set(std::string_view key, double value);
    void set(std::string_view key, std::string_view value);
    void set(std::string_view key, const char* value) { set(key, std::string_view(value)); }
    void set(std::string_view key, Vec2 value);
    void set(std::string_view key, Vec3 value);

    const std::string& text() const { return out_; }

    // Writes the file, and either the old contents or the new ones survive an
    // interruption — never half of each. See write_text_file_atomic().
    bool write(const std::filesystem::path& path) const;

private:
    void begin_line(std::string_view key);

    std::string out_;
};

// ------------------------------------------------------------ the escaping
//
// Values are written bare — `name = Alice` — because the file is meant to be
// opened and edited by a person. A value is quoted only when writing it bare
// would not survive the round trip: when it is empty, when it begins or ends
// with a space (which the reader trims), when it contains a newline, a
// carriage return, a backslash or a leading quote. Inside quotes, `\\`, `\n`,
// `\r` and `\"` are the four escapes, and there are no others.
//
// These two are the format's edges, exposed because they are what the
// round-trip test checks and because a tool that wants to build one line by
// hand should use the same rule the writer does.

std::string quote_value(std::string_view value);

// Returns the value with quotes removed and escapes expanded. A string that is
// not quoted comes back trimmed and otherwise unchanged.
std::string unquote_value(std::string_view text);

// How this format spells one value, with no key and no newline around it.
// SaveWriter and Config both go through these, so there is exactly one place
// that decides what a float looks like on disk — the shortest spelling that
// reads back identical, which is what step 20b's round-trip measurement was
// about. A string comes back quoted only when it has to be.
std::string value_text(bool value);
std::string value_text(long long value);
std::string value_text(float value);
std::string value_text(double value);
std::string value_text(Vec2 value);
std::string value_text(Vec3 value);
inline std::string value_text(int value) { return value_text(static_cast<long long>(value)); }

}  // namespace d1::game
