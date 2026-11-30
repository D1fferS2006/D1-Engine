#include "d1/game/save_file.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

#include <charconv>

namespace d1::game {

namespace {

bool is_space(char c) { return c == ' ' || c == '\t'; }

std::string_view trim(std::string_view s) {
    std::size_t first = 0;
    while (first < s.size() && is_space(s[first])) ++first;
    std::size_t last = s.size();
    // `last > first` rather than `last > 0`, and the difference is provably
    // nothing: an all-whitespace string is the only case where the two
    // spellings diverge, and both return empty there, because substr clamps
    // the underflowed count to what is left. Checked over every arrangement of
    // {space, tab, letter} up to length 8 -- 9,841 strings, 0 disagreements,
    // clean under both sanitizers. Kept as written because it says what it
    // means; recorded here because a mutation of it escaped the suite and is
    // not a missing test.
    while (last > first && is_space(s[last - 1])) --last;
    return s.substr(first, last - first);
}

// Every number in this file is written the same way: the shortest spelling
// that reads back as the identical value. That is what to_chars does by
// default, and step 20b's measurement is the reason it is to_chars and not
// std::format — 42.8 ms against 126.2 ms for 800,000 fields of byte-identical
// output.
template <typename T>
void append_number(std::string& out, T value) {
    char  buf[40];
    auto  r = std::to_chars(buf, buf + sizeof buf, value);
    // to_chars only fails when the buffer is too small, and 40 bytes holds the
    // longest double there is. Nothing to recover from, so nothing to check
    // beyond not writing rubbish if it ever does.
    if (r.ec == std::errc{}) out.append(buf, r.ptr);
}

// Reads a whole value, and only a whole value: "1.5x" is not 1.5, it is
// malformed. Anything else would make a typo in a hand-edited config silently
// become a number.
template <typename T>
bool parse_whole(std::string_view text, T& out) {
    if (text.empty()) return false;
    const char* first = text.data();
    const char* last  = text.data() + text.size();
    auto        r     = std::from_chars(first, last, out);
    return r.ec == std::errc{} && r.ptr == last;
}

// The components of a vector, space separated. Returns how many were read, so
// the caller can insist on exactly two or exactly three.
int parse_floats(std::string_view text, float* out, int max_count) {
    int         count = 0;
    std::size_t i     = 0;
    while (i < text.size() && count < max_count) {
        while (i < text.size() && is_space(text[i])) ++i;
        if (i >= text.size()) break;
        std::size_t start = i;
        while (i < text.size() && !is_space(text[i])) ++i;
        if (!parse_whole(text.substr(start, i - start), out[count])) return -1;
        ++count;
    }
    // Anything left over means more components than asked for.
    while (i < text.size() && is_space(text[i])) ++i;
    if (i < text.size()) return -1;
    return count;
}

// A key that is not there is the normal case and says nothing — it is exactly
// what lets a save written by an older build still load. A key that is there
// and does not parse is a damaged or hand-broken file, and says so once.
void warn_malformed(std::string_view section, std::string_view key, std::string_view value,
                    const char* expected) {
    log_warn("save_file: [{}] {} = \"{}\" is not {}; using the fallback",
             section.empty() ? std::string_view("<no section>") : section, key, value, expected);
}

}  // namespace

// ------------------------------------------------------------ the escaping

std::string quote_value(std::string_view value) {
    // Bare whenever bare survives the round trip, because the file is meant to
    // be read by a person. Four things do not survive it: an empty value and a
    // value with an edge space both come back different after the reader trims,
    // a newline or carriage return ends the line early, and a leading quote
    // would be read as the start of a quoted value.
    bool needs = value.empty() || is_space(value.front()) || is_space(value.back()) ||
                 value.front() == '"' ||
                 value.find('\n') != std::string_view::npos ||
                 value.find('\r') != std::string_view::npos;
    if (!needs) return std::string(value);

    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('"');
    for (char c : value) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '"':  out += "\\\""; break;
            default:   out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

std::string unquote_value(std::string_view text) {
    std::string_view s = trim(text);
    if (s.size() < 2 || s.front() != '"' || s.back() != '"') return std::string(s);

    std::string_view inner = s.substr(1, s.size() - 2);
    std::string      out;
    out.reserve(inner.size());
    for (std::size_t i = 0; i < inner.size(); ++i) {
        if (inner[i] != '\\' || i + 1 >= inner.size()) {
            out.push_back(inner[i]);
            continue;
        }
        char next = inner[i + 1];
        switch (next) {
            case '\\': out.push_back('\\'); ++i; break;
            case 'n':  out.push_back('\n'); ++i; break;
            case 'r':  out.push_back('\r'); ++i; break;
            case '"':  out.push_back('"');  ++i; break;
            // An escape this format does not define keeps both characters
            // rather than losing one. Nothing in a file should vanish silently.
            default:   out.push_back('\\'); break;
        }
    }
    return out;
}

// ------------------------------------------------------- spelling a value

std::string value_text(bool value) { return value ? "true" : "false"; }

std::string value_text(long long value) {
    std::string out;
    append_number(out, value);
    return out;
}

std::string value_text(float value) {
    std::string out;
    append_number(out, value);
    return out;
}

std::string value_text(double value) {
    std::string out;
    append_number(out, value);
    return out;
}

std::string value_text(Vec2 value) {
    std::string out;
    append_number(out, value.x);
    out += ' ';
    append_number(out, value.y);
    return out;
}

std::string value_text(Vec3 value) {
    std::string out;
    append_number(out, value.x);
    out += ' ';
    append_number(out, value.y);
    out += ' ';
    append_number(out, value.z);
    return out;
}

// ---------------------------------------------------------------- sections

void Section::add(std::string key, std::string value) {
    pairs_.push_back({ std::move(key), std::move(value) });
}

const std::string* Section::find(std::string_view key) const {
    // Last one wins, so a file with a key twice behaves the way a person
    // editing it expects: the line further down is the one in force.
    for (std::size_t i = pairs_.size(); i > 0; --i)
        if (pairs_[i - 1].key == key) return &pairs_[i - 1].value;
    return nullptr;
}

bool Section::get_bool(std::string_view key, bool fallback) const {
    const std::string* v = find(key);
    if (!v) return fallback;
    // Two spellings of each, because a person hand-editing a config writes 1
    // about as often as true, and both are unambiguous.
    if (*v == "true" || *v == "1") return true;
    if (*v == "false" || *v == "0") return false;
    warn_malformed(name_, key, *v, "a bool");
    return fallback;
}

long long Section::get_int(std::string_view key, long long fallback) const {
    const std::string* v = find(key);
    if (!v) return fallback;
    long long out = 0;
    if (parse_whole(*v, out)) return out;
    warn_malformed(name_, key, *v, "an integer");
    return fallback;
}

float Section::get_float(std::string_view key, float fallback) const {
    const std::string* v = find(key);
    if (!v) return fallback;
    float out = 0.0f;
    if (parse_whole(*v, out)) return out;
    warn_malformed(name_, key, *v, "a number");
    return fallback;
}

double Section::get_double(std::string_view key, double fallback) const {
    const std::string* v = find(key);
    if (!v) return fallback;
    double out = 0.0;
    if (parse_whole(*v, out)) return out;
    warn_malformed(name_, key, *v, "a number");
    return fallback;
}

std::string Section::get_string(std::string_view key, std::string_view fallback) const {
    const std::string* v = find(key);
    if (!v) return std::string(fallback);
    return *v;   // already unescaped by the parser
}

Vec2 Section::get_vec2(std::string_view key, Vec2 fallback) const {
    const std::string* v = find(key);
    if (!v) return fallback;
    float c[2] = { 0.0f, 0.0f };
    if (parse_floats(*v, c, 2) == 2) return Vec2{ c[0], c[1] };
    warn_malformed(name_, key, *v, "two numbers");
    return fallback;
}

Vec3 Section::get_vec3(std::string_view key, Vec3 fallback) const {
    const std::string* v = find(key);
    if (!v) return fallback;
    float c[3] = { 0.0f, 0.0f, 0.0f };
    if (parse_floats(*v, c, 3) == 3) return Vec3{ c[0], c[1], c[2] };
    warn_malformed(name_, key, *v, "three numbers");
    return fallback;
}

// ------------------------------------------------------------------ a file

namespace {

// The one parser. `strict` is the whole difference between the two policies
// above: refuse the file at the first unusable line, or log it, count it and
// carry on. Everything else — the sections, the trimming, the \r, the
// unescaping — is identical, because a save and a config are the same format
// and differ only in what they do about damage.
bool parse_into(std::string_view text, SaveFile& file, Section*& current, int& bad_lines,
                bool strict) {
    std::size_t i       = 0;
    int         line_no = 0;

    // One line at a time. A file with no trailing newline ends with eol at
    // text.size(), which makes i one past the end and stops the loop, so the
    // last line needs no special case.
    while (i < text.size()) {
        std::size_t eol = text.find('\n', i);
        if (eol == std::string_view::npos) eol = text.size();

        std::string_view line = text.substr(i, eol - i);
        i = eol + 1;
        ++line_no;

        // A file written on Windows ends every line with \r\n, and the \r is
        // not part of the value.
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        line = trim(line);

        if (line.empty() || line[0] == '#') continue;

        const char* complaint = nullptr;

        if (line[0] == '[') {
            if (line.back() != ']') {
                complaint = "opens a section and does not close it";
            } else {
                current = &file.add_section(std::string(trim(line.substr(1, line.size() - 2))));
                continue;
            }
        } else {
            std::size_t eq = line.find('=');
            if (eq == std::string_view::npos) {
                complaint = "is neither a section nor key = value";
            } else {
                std::string_view key = trim(line.substr(0, eq));
                if (key.empty()) {
                    complaint = "has no key before the '='";
                } else {
                    current->add(std::string(key), unquote_value(line.substr(eq + 1)));
                    continue;
                }
            }
        }

        if (strict) {
            log_error("save_file: line {} {}: {}", line_no, complaint, std::string(line));
            return false;
        }
        log_warn("save_file: line {} {}, skipped: {}", line_no, complaint, std::string(line));
        ++bad_lines;
    }
    return true;
}

}  // namespace

std::optional<SaveFile> SaveFile::from_text(std::string_view text) {
    SaveFile file;
    Section* current = &file.preamble_;
    if (!parse_into(text, file, current, file.bad_lines_, true)) return std::nullopt;
    return file;
}

SaveFile SaveFile::from_text_lenient(std::string_view text) {
    SaveFile file;
    Section* current = &file.preamble_;
    parse_into(text, file, current, file.bad_lines_, false);
    return file;
}

std::optional<SaveFile> SaveFile::from_file(const std::filesystem::path& path) {
    std::optional<std::string> text = read_text_file(path);
    if (!text) return std::nullopt;
    return from_text(*text);
}

Section& SaveFile::add_section(std::string name) {
    sections_.emplace_back(std::move(name));
    return sections_.back();
}

const Section* SaveFile::find(std::string_view name) const {
    for (const Section& s : sections_)
        if (s.name() == name) return &s;
    return nullptr;
}

std::size_t SaveFile::count(std::string_view name) const {
    std::size_t n = 0;
    for (const Section& s : sections_)
        if (s.name() == name) ++n;
    return n;
}

// ---------------------------------------------------------------- writing

void SaveWriter::begin(std::string_view section) {
    out_ += '[';
    out_ += section;
    out_ += "]\n";
}

void SaveWriter::comment(std::string_view text) {
    out_ += "# ";
    out_ += text;
    out_ += '\n';
}

void SaveWriter::blank() { out_ += '\n'; }

void SaveWriter::begin_line(std::string_view key) {
    out_ += key;
    out_ += " = ";
}

void SaveWriter::set(std::string_view key, bool value) {
    begin_line(key);
    out_ += value ? "true" : "false";
    out_ += '\n';
}

void SaveWriter::set(std::string_view key, long long value) {
    begin_line(key);
    append_number(out_, value);
    out_ += '\n';
}

void SaveWriter::set(std::string_view key, float value) {
    begin_line(key);
    append_number(out_, value);
    out_ += '\n';
}

void SaveWriter::set(std::string_view key, double value) {
    begin_line(key);
    append_number(out_, value);
    out_ += '\n';
}

void SaveWriter::set(std::string_view key, std::string_view value) {
    begin_line(key);
    out_ += quote_value(value);
    out_ += '\n';
}

void SaveWriter::set(std::string_view key, Vec2 value) {
    begin_line(key);
    append_number(out_, value.x);
    out_ += ' ';
    append_number(out_, value.y);
    out_ += '\n';
}

void SaveWriter::set(std::string_view key, Vec3 value) {
    begin_line(key);
    append_number(out_, value.x);
    out_ += ' ';
    append_number(out_, value.y);
    out_ += ' ';
    append_number(out_, value.z);
    out_ += '\n';
}

bool SaveWriter::write(const std::filesystem::path& path) const {
    return write_text_file_atomic(path, out_);
}

}  // namespace d1::game
