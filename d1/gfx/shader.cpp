#include "d1/gfx/shader.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

#include <glad/gl.h>

#include <charconv>
#include <utility>
#include <vector>

namespace d1::gfx {
namespace {

// ------------------------------------------------------- reading the log

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// Reads digits starting at `i`, advancing it. Returns -1 if there were none.
int read_int(std::string_view s, size_t& i) {
    const size_t begin = i;
    while (i < s.size() && is_digit(s[i])) ++i;
    if (i == begin) return -1;

    int value = 0;
    // from_chars is the parse that cannot throw and cannot allocate. It also
    // cannot silently half-succeed, which atoi does.
    const std::from_chars_result r = std::from_chars(s.data() + begin, s.data() + i, value);
    return r.ec == std::errc{} ? value : -1;
}

struct LogLocation {
    bool   found  = false;
    size_t begin  = 0;   // where the location text starts in the log line
    size_t end    = 0;   // one past where it ends
    int    line   = 0;   // 1-based line in the shader source
    int    column = -1;  // 1-based, or -1 when the vendor does not say
};

// Finds "0:12", "0(12)" or "0:12(5)" anywhere in the line. The first number is
// the index of the source string handed to glShaderSource; we always hand over
// exactly one, so it is always 0 and carries no information.
LogLocation find_location(std::string_view s) {
    LogLocation loc;

    size_t i = 0;
    while (i < s.size() && !is_digit(s[i])) ++i;
    if (i == s.size()) return loc;

    const size_t begin = i;
    if (read_int(s, i) < 0) return loc;
    if (i == s.size()) return loc;

    const char separator = s[i];
    if (separator != ':' && separator != '(') return loc;
    ++i;

    const int line = read_int(s, i);
    if (line < 0) return loc;

    if (separator == '(') {
        // NVIDIA: 0(12)
        if (i < s.size() && s[i] == ')') ++i;
    } else if (i < s.size() && s[i] == '(') {
        // Mesa: 0:12(5) — the number in brackets is the column
        ++i;
        loc.column = read_int(s, i);
        if (i < s.size() && s[i] == ')') ++i;
    }

    loc.found = true;
    loc.begin = begin;
    loc.end   = i;
    loc.line  = line;
    return loc;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

// Whatever follows the location, with the punctuation that used to join it to
// the location removed: "): error: x" becomes "error: x".
std::string_view strip_leading_separators(std::string_view s) {
    s = trim(s);
    while (!s.empty() && (s.front() == ':' || s.front() == ')')) {
        s.remove_prefix(1);
        s = trim(s);
    }
    return s;
}

// The same at the other end, for whatever came *before* the location — AMD's
// "ERROR: " prefix. Only the joining colon goes; a message's own trailing
// punctuation is left alone, because "unexpected ')'" ends in one meaningfully.
std::string_view strip_trailing_separators(std::string_view s) {
    s = trim(s);
    while (!s.empty() && s.back() == ':') {
        s.remove_suffix(1);
        s = trim(s);
    }
    return s;
}

// Line `number` of the source, 1-based. Empty when there is no such line.
std::string_view source_line(std::string_view source, int number) {
    if (number < 1) return {};

    int    current = 1;
    size_t begin   = 0;
    while (current < number) {
        const size_t newline = source.find('\n', begin);
        if (newline == std::string_view::npos) return {};
        begin = newline + 1;
        ++current;
    }

    const size_t end = source.find('\n', begin);
    return trim(source.substr(begin, end == std::string_view::npos ? end : end - begin));
}

// ------------------------------------------------------ compiling and linking

// The driver's log for a shader or a program, whichever getter is passed in.
std::string info_log(unsigned name, bool is_program) {
    GLint length = 0;
    if (is_program) {
        glGetProgramiv(name, GL_INFO_LOG_LENGTH, &length);
    } else {
        glGetShaderiv(name, GL_INFO_LOG_LENGTH, &length);
    }
    if (length <= 1) return {};  // 1 is just the terminator

    std::string log(static_cast<size_t>(length), '\0');
    if (is_program) {
        glGetProgramInfoLog(name, length, nullptr, log.data());
    } else {
        glGetShaderInfoLog(name, length, nullptr, log.data());
    }

    // The reported length includes the terminating zero; the string should not.
    const size_t zero = log.find('\0');
    if (zero != std::string::npos) log.resize(zero);
    return log;
}

// Compiles one stage. Returns 0 on failure, having logged why.
unsigned compile_stage(GLenum type, std::string_view source, std::string_view label) {
    const unsigned shader = glCreateShader(type);

    // One source string, not several. That is what keeps the line numbers in
    // the driver's log equal to the line numbers in the file — prepending even
    // a single line here would shift every error by one and quietly make every
    // message wrong.
    const char* const   text   = source.data();
    const GLint         length = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &text, &length);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);

    const std::string log = info_log(shader, false);
    if (!log.empty()) {
        const std::string annotated = annotate_shader_log(log, label, source);
        if (compiled == GL_TRUE) {
            log_warn("shader warnings in {}:\n{}", label, annotated);
        } else {
            log_error("shader failed to compile:\n{}", annotated);
        }
    }

    if (compiled == GL_TRUE) return shader;
    glDeleteShader(shader);
    return 0;
}

unsigned build_program(std::string_view vertex_src, std::string_view fragment_src,
                       std::string_view vertex_label, std::string_view fragment_label) {
    const unsigned vs = compile_stage(GL_VERTEX_SHADER, vertex_src, vertex_label);
    if (vs == 0) return 0;

    const unsigned fs = compile_stage(GL_FRAGMENT_SHADER, fragment_src, fragment_label);
    if (fs == 0) {
        glDeleteShader(vs);
        return 0;
    }

    const unsigned program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    // Detached and deleted either way: once linked, the program holds its own
    // copy of the compiled code and the stage objects are rubbish.
    glDetachShader(program, vs);
    glDetachShader(program, fs);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == GL_TRUE) return program;

    // A link error is about the two stages disagreeing — an `out` in the
    // vertex shader with no matching `in` in the fragment shader, usually —
    // so it belongs to neither file and is printed as the driver wrote it.
    log_error("shader failed to link ({} + {}):\n{}", vertex_label, fragment_label,
              info_log(program, true));
    glDeleteProgram(program);
    return 0;
}

}  // namespace

// --------------------------------------------------------------- annotation

std::string annotate_shader_log(std::string_view driver_log, std::string_view file_label,
                                std::string_view source) {
    std::string out;

    size_t begin = 0;
    while (begin <= driver_log.size()) {
        const size_t newline = driver_log.find('\n', begin);
        const std::string_view raw =
            driver_log.substr(begin, newline == std::string_view::npos ? newline : newline - begin);
        begin = (newline == std::string_view::npos) ? driver_log.size() + 1 : newline + 1;

        const std::string_view line = trim(raw);
        if (line.empty()) continue;

        const LogLocation loc = find_location(line);
        if (!loc.found) {
            // Not a message about a place in the file — a summary line, or a
            // vendor format nobody here has seen. Pass it through as it came.
            out += line;
            out += '\n';
            continue;
        }

        const std::string_view before  = strip_trailing_separators(line.substr(0, loc.begin));
        const std::string_view message = strip_leading_separators(line.substr(loc.end));

        out += std::format("{}:{}: ", file_label, loc.line);
        if (!before.empty()) {
            out += before;   // AMD's leading "ERROR"
            out += ": ";
        }
        out += message;
        out += '\n';

        const std::string_view text = source_line(source, loc.line);
        if (text.empty()) continue;

        out += std::format("{:5} | {}\n", loc.line, text);

        // No caret under the offending character, deliberately. Mesa is the
        // only vendor of the three that reports a column at all, and measuring
        // it on this machine (Mesa 26.1.8) found it counts a *run* of
        // whitespace as one column: the same error at indent 0, 4 and 8 spaces
        // reported columns 27, 28 and 28, where the character actually sits at
        // 27, 31 and 35. Since shader code is indented, a caret drawn from that
        // number points confidently at the wrong character — which is worse
        // than not drawing one. The column is still parsed, because it has to
        // be consumed for the message to read cleanly.
    }

    if (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

// ------------------------------------------------------------------- Shader

Shader::~Shader() { destroy(); }

Shader::Shader(Shader&& other) noexcept
    : program_(std::exchange(other.program_, 0)),
      vertex_path_(std::move(other.vertex_path_)),
      fragment_path_(std::move(other.fragment_path_)),
      vertex_watch_(std::move(other.vertex_watch_)),
      fragment_watch_(std::move(other.fragment_watch_)),
      uniforms_(std::move(other.uniforms_)),
      warned_(std::move(other.warned_)) {}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this == &other) return *this;
    destroy();
    program_        = std::exchange(other.program_, 0);
    vertex_path_    = std::move(other.vertex_path_);
    fragment_path_  = std::move(other.fragment_path_);
    vertex_watch_   = std::move(other.vertex_watch_);
    fragment_watch_ = std::move(other.fragment_watch_);
    uniforms_       = std::move(other.uniforms_);
    warned_         = std::move(other.warned_);
    return *this;
}

void Shader::destroy() {
    if (program_ != 0) glDeleteProgram(program_);
    program_ = 0;
    uniforms_.clear();
    warned_.clear();
}

Shader Shader::from_files(std::filesystem::path vertex, std::filesystem::path fragment) {
    Shader shader;
    shader.vertex_path_    = std::move(vertex);
    shader.fragment_path_  = std::move(fragment);
    shader.vertex_watch_   = FileWatch(shader.vertex_path_);
    shader.fragment_watch_ = FileWatch(shader.fragment_path_);

    const unsigned program = shader.build_from_disk();
    if (program != 0) shader.adopt(program);
    return shader;
}

Shader Shader::from_source(std::string_view vertex_src, std::string_view fragment_src,
                           std::string_view label) {
    Shader shader;
    const unsigned program = build_program(vertex_src, fragment_src, label, label);
    if (program != 0) shader.adopt(program);
    return shader;
}

unsigned Shader::build_from_disk() const {
    const std::optional<std::string> vertex_src   = read_text_file(vertex_path_);
    const std::optional<std::string> fragment_src = read_text_file(fragment_path_);
    if (!vertex_src || !fragment_src) return 0;

    return build_program(*vertex_src, *fragment_src, asset_label(vertex_path_),
                         asset_label(fragment_path_));
}

void Shader::adopt(unsigned program) {
    if (program_ != 0) glDeleteProgram(program_);
    program_ = program;
    uniforms_.clear();
    warned_.clear();
    cache_uniforms();
}

bool Shader::reload() {
    if (vertex_path_.empty()) {
        log_warn("shader reload: this shader was built from source, so there is nothing to re-read");
        return false;
    }

    const unsigned program = build_from_disk();
    if (program == 0) {
        // The errors have already been printed. Keeping the old program is the
        // whole point of building the new one separately.
        log_warn("shader reload failed — keeping the last program that worked");
        return false;
    }

    adopt(program);
    log_info("shader reloaded: {}", asset_label(fragment_path_));
    return true;
}

bool Shader::reload_if_changed() {
    // Both watches are polled every time. Writing this as `a.changed() ||
    // b.changed()` would skip the second whenever the first fired, leaving it
    // holding a stale timestamp and reloading a second time for no reason.
    const bool vertex_changed   = vertex_watch_.changed();
    const bool fragment_changed = fragment_watch_.changed();
    if (!vertex_changed && !fragment_changed) return false;

    return reload();
}

void Shader::bind() const { glUseProgram(program_); }

void Shader::cache_uniforms() {
    GLint count = 0;
    glGetProgramiv(program_, GL_ACTIVE_UNIFORMS, &count);
    if (count <= 0) return;

    GLint max_length = 0;
    glGetProgramiv(program_, GL_ACTIVE_UNIFORM_MAX_LENGTH, &max_length);
    if (max_length <= 0) return;

    std::vector<char> name(static_cast<size_t>(max_length));
    for (GLint i = 0; i < count; ++i) {
        GLsizei length = 0;
        GLint   size   = 0;
        GLenum  type   = 0;
        glGetActiveUniform(program_, static_cast<GLuint>(i), max_length, &length, &size, &type,
                           name.data());

        const std::string text(name.data(), static_cast<size_t>(length));
        const GLint       location = glGetUniformLocation(program_, text.c_str());

        // A uniform inside a uniform block has no location of its own — it is
        // written through the buffer instead. Skipped rather than stored as -1.
        if (location < 0) continue;

        uniforms_[text] = location;

        // Arrays are reported as "u_lights[0]". Store the bare name too, so
        // set("u_lights", ...) finds the first element the obvious way.
        if (text.size() > 3 && text.compare(text.size() - 3, 3, "[0]") == 0) {
            uniforms_[text.substr(0, text.size() - 3)] = location;
        }
    }
}

int Shader::location(std::string_view name) const {
    const auto it = uniforms_.find(name);
    return it == uniforms_.end() ? -1 : it->second;
}

void Shader::warn_missing(std::string_view name) {
    // Once per name. A uniform set every frame would otherwise fill the log
    // with the same line sixty times a second and hide everything else.
    if (warned_.find(name) != warned_.end()) return;
    warned_.emplace(name);
    log_warn("shader uniform '{}' is not in the program (unused uniforms are removed by the "
             "GLSL compiler, so this is often a value nothing reads)", name);
}

void Shader::set(std::string_view name, int value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    glProgramUniform1i(program_, loc, value);
}

void Shader::set(std::string_view name, float value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    glProgramUniform1f(program_, loc, value);
}

void Shader::set(std::string_view name, Vec2 value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    glProgramUniform2f(program_, loc, value.x, value.y);
}

void Shader::set(std::string_view name, Vec3 value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    glProgramUniform3f(program_, loc, value.x, value.y, value.z);
}

void Shader::set(std::string_view name, Vec4 value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    glProgramUniform4f(program_, loc, value.x, value.y, value.z, value.w);
}

void Shader::set(std::string_view name, const Mat3& value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    // GL_FALSE: our matrices are already column-major, so nothing is transposed
    // on the way across. See the note at the top of math/mat.h.
    glProgramUniformMatrix3fv(program_, loc, 1, GL_FALSE, data(value));
}

void Shader::set(std::string_view name, const Mat4& value) {
    const int loc = location(name);
    if (loc < 0) { warn_missing(name); return; }
    glProgramUniformMatrix4fv(program_, loc, 1, GL_FALSE, data(value));
}

}  // namespace d1::gfx
