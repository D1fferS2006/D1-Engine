#include "d1/game/config.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

namespace d1::game {

Config Config::load(std::filesystem::path path) {
    Config cfg;
    cfg.path_ = std::move(path);

    // A first run is not a failure, and must not log like one. exists() is
    // asked rather than letting the read fail, because read_text_file logs an
    // error and this is the one caller for which there is nothing wrong.
    std::error_code ec;
    if (!std::filesystem::exists(cfg.path_, ec)) return cfg;

    std::optional<std::string> text = read_text_file(cfg.path_);
    if (!text) return cfg;   // unreadable, already logged; defaults stand

    cfg.file_ = SaveFile::from_text_lenient(*text);
    if (cfg.file_.bad_lines() > 0)
        log_warn("config: {} line(s) in {} could not be used and were skipped",
                 cfg.file_.bad_lines(), cfg.path_.string());
    return cfg;
}

Config Config::from_text(std::string_view text, std::filesystem::path path) {
    Config cfg;
    cfg.path_ = std::move(path);
    cfg.file_ = SaveFile::from_text_lenient(text);
    return cfg;
}

// ------------------------------------------------------------------ saving

bool Config::save_as(const std::filesystem::path& path) const {
    std::string out;
    if (!header_.empty()) {
        out += "# ";
        out += header_;
        out += '\n';
    }

    // Keys written before any section header keep their place at the top.
    for (const KeyValue& kv : file_.preamble().pairs()) {
        out += kv.key;
        out += " = ";
        out += quote_value(kv.value);
        out += '\n';
    }

    for (const Section& s : file_.sections()) {
        if (!out.empty()) out += '\n';
        out += '[';
        out += s.name();
        out += "]\n";
        // Every pair, including ones this build has never asked about: a newer
        // build's settings must survive an older build being run.
        for (const KeyValue& kv : s.pairs()) {
            out += kv.key;
            out += " = ";
            out += quote_value(kv.value);
            out += '\n';
        }
    }

    return write_text_file_atomic(path, out);
}

bool Config::save() const {
    if (path_.empty()) {
        log_error("config: save() with no path; use save_as()");
        return false;
    }
    return save_as(path_);
}

// ----------------------------------------------------------------- lookups

Section& Config::section_for(std::string_view name) {
    for (Section& s : file_.sections_)
        if (s.name() == name) return s;
    return file_.add_section(std::string(name));
}

const std::string* Config::raw(std::string_view section, std::string_view key) const {
    const Section* s = section.empty() ? &file_.preamble() : file_.find(section);
    if (!s) return nullptr;
    return s->find(key);
}

void Config::put(std::string_view section, std::string_view key, std::string value) {
    Section& s = section.empty() ? file_.preamble_ : section_for(section);
    for (KeyValue& kv : s.pairs_) {
        if (kv.key == key) {
            if (kv.value != value) {
                kv.value = std::move(value);
                dirty_   = true;
            }
            return;
        }
    }
    s.add(std::string(key), std::move(value));
    dirty_ = true;
}

bool Config::has(std::string_view section, std::string_view key) const {
    return raw(section, key) != nullptr;
}

// ---- reading, which also declares ---------------------------------------
//
// Each of these is the same three lines: if the key is there, read it through
// Section's parsing and its warning; if it is not, record the default so the
// file written back lists it.

bool Config::get_bool(std::string_view section, std::string_view key, bool fallback) {
    if (const Section* s = section.empty() ? &file_.preamble() : file_.find(section))
        if (s->has(key)) return s->get_bool(key, fallback);
    put(section, key, value_text(fallback));
    return fallback;
}

long long Config::get_int(std::string_view section, std::string_view key, long long fallback) {
    if (const Section* s = section.empty() ? &file_.preamble() : file_.find(section))
        if (s->has(key)) return s->get_int(key, fallback);
    put(section, key, value_text(fallback));
    return fallback;
}

float Config::get_float(std::string_view section, std::string_view key, float fallback) {
    if (const Section* s = section.empty() ? &file_.preamble() : file_.find(section))
        if (s->has(key)) return s->get_float(key, fallback);
    put(section, key, value_text(fallback));
    return fallback;
}

std::string Config::get_string(std::string_view section, std::string_view key,
                               std::string_view fallback) {
    if (const Section* s = section.empty() ? &file_.preamble() : file_.find(section))
        if (s->has(key)) return s->get_string(key, fallback);
    put(section, key, std::string(fallback));
    return std::string(fallback);
}

Vec2 Config::get_vec2(std::string_view section, std::string_view key, Vec2 fallback) {
    if (const Section* s = section.empty() ? &file_.preamble() : file_.find(section))
        if (s->has(key)) return s->get_vec2(key, fallback);
    put(section, key, value_text(fallback));
    return fallback;
}

// ---- writing -------------------------------------------------------------

void Config::set_bool(std::string_view section, std::string_view key, bool value) {
    put(section, key, value_text(value));
}

void Config::set_int(std::string_view section, std::string_view key, long long value) {
    put(section, key, value_text(value));
}

void Config::set_float(std::string_view section, std::string_view key, float value) {
    put(section, key, value_text(value));
}

void Config::set_string(std::string_view section, std::string_view key, std::string_view value) {
    put(section, key, std::string(value));
}

void Config::set_vec2(std::string_view section, std::string_view key, Vec2 value) {
    put(section, key, value_text(value));
}

}  // namespace d1::game
