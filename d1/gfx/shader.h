// d1/gfx/shader.h
//
// What it does: turns two text files — a vertex shader and a fragment shader —
// into a GPU program that can be bound and given values to work with.
//
// Why it exists: shaders are the only part of the renderer that runs on the
// GPU, and the raw OpenGL path to getting one is five calls that each fail
// quietly and a driver log that arrives as an undifferentiated blob of text.
// This wraps that once: compile, link, report failures against the file and
// line they came from, and free the program when the object goes away.
//
// Two things here matter more than they look:
//
// **Uniform lookup is cached.** A uniform is a value the CPU hands the shader —
// a matrix, a colour, the time. Asking OpenGL where one lives is a round trip
// to the driver, and a renderer would otherwise do that for every value of
// every material of every object, every frame. The locations are read once
// when the program links, so setting one by name afterwards is a lookup in a
// small map.
//
// **Reloading keeps the last program that worked.** Save a broken shader while
// the game is running and the errors print, the old program stays bound, and
// the next save fixes it. A reload that swapped in a failed program would take
// the window down with it, which is the opposite of the point.
//
// How it connects: platform/FileWatch does the noticing for hot reload, so a
// Shader made from files hot-reloads by itself — call reload_if_changed() once
// a frame. Step 5's Material will own a Shader and a set of values for it.
//
// Setting a uniform does not require the shader to be bound: these use the
// glProgramUniform* calls, which name the program, so there is no hidden "and
// it must be the current one" rule to forget.

#pragma once

#include "d1/math/mat.h"
#include "d1/math/vec.h"
#include "d1/platform/file_watch.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace d1::gfx {

class Shader {
public:
    Shader() = default;
    ~Shader();

    // A shader owns a GPU program. Two objects believing they own one program
    // would double-delete it, so it moves and does not copy.
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;
    Shader(const Shader&)            = delete;
    Shader& operator=(const Shader&) = delete;

    // The normal way. Failure is not fatal and not thrown: the errors are
    // logged and the result reports ok() == false, so a caller decides whether
    // a missing shader is worth exiting over.
    static Shader from_files(std::filesystem::path vertex, std::filesystem::path fragment);

    // For shaders the engine generates rather than loads — a blit, a default
    // material. These cannot hot reload, because there is no file to watch.
    static Shader from_source(std::string_view vertex_src, std::string_view fragment_src,
                              std::string_view label = "<memory>");

    bool ok() const { return program_ != 0; }
    void bind() const;

    // Re-reads the files and rebuilds. True if the new program linked; false
    // leaves the existing one exactly as it was.
    bool reload();

    // The one to call every frame. Costs a timestamp check four times a second
    // and nothing else.
    bool reload_if_changed();

    // A name the shader does not use is not an error — the GLSL compiler
    // removes uniforms that nothing reads, so a value that stops being used
    // silently stops existing. Setting one is ignored, and warned about once.
    //
    // Note there is no double overload, on purpose: set("u_scale", 0.5) will
    // not compile, and set("u_scale", 0.5f) will. The engine is float.
    void set(std::string_view name, int value);
    void set(std::string_view name, float value);
    void set(std::string_view name, Vec2 value);
    void set(std::string_view name, Vec3 value);
    void set(std::string_view name, Vec4 value);
    void set(std::string_view name, const Mat3& value);
    void set(std::string_view name, const Mat4& value);

    // -1 when the program does not have it. Rarely needed directly.
    int location(std::string_view name) const;

    unsigned id() const { return program_; }

private:
    void     adopt(unsigned program);   // replaces the current program, frees the old
    void     destroy();
    void     cache_uniforms();
    void     warn_missing(std::string_view name);
    unsigned build_from_disk() const;

    unsigned program_ = 0;  // an OpenGL program name; 0 is "none"

    std::filesystem::path vertex_path_;
    std::filesystem::path fragment_path_;
    FileWatch             vertex_watch_;
    FileWatch             fragment_watch_;

    // std::less<> is what lets a std::string_view be looked up without first
    // building a std::string to search with. A map rather than a hash table
    // because a shader has a handful of uniforms, and comparing a few short
    // strings beats hashing one.
    std::map<std::string, int, std::less<>> uniforms_;
    std::set<std::string, std::less<>>      warned_;
};

// Rewrites a driver's shader log into the form a compiler error takes:
//
//     shaders/flat.frag:17: error: syntax error, unexpected FLOATCONSTANT
//        17 | frag_colour = vec4(colour 1.0);
//
// Exposed because it is the one part of loading a shader with a right answer,
// and so the one part worth testing. Every vendor words its log differently —
// Mesa writes `0:12(5): error:`, NVIDIA writes `0(12) : error C1035:`, AMD
// writes `ERROR: 0:12:` — and a line that matches none of those is passed
// through untouched rather than mangled or dropped.
std::string annotate_shader_log(std::string_view driver_log, std::string_view file_label,
                                std::string_view source);

}  // namespace d1::gfx
