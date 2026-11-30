#include "d1/gfx/gl_debug.h"

#include <glad/gl.h>

#include <cstdio>

namespace d1::gfx {
namespace {

const char* source_name(GLenum v) {
    switch (v) {
        case GL_DEBUG_SOURCE_API:             return "api";
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM:   return "window-system";
        case GL_DEBUG_SOURCE_SHADER_COMPILER: return "shader-compiler";
        case GL_DEBUG_SOURCE_THIRD_PARTY:     return "third-party";
        case GL_DEBUG_SOURCE_APPLICATION:     return "application";
        default:                              return "other";
    }
}

const char* type_name(GLenum v) {
    switch (v) {
        case GL_DEBUG_TYPE_ERROR:               return "ERROR";
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "deprecated";
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  return "UNDEFINED";
        case GL_DEBUG_TYPE_PORTABILITY:         return "portability";
        case GL_DEBUG_TYPE_PERFORMANCE:         return "performance";
        case GL_DEBUG_TYPE_MARKER:              return "marker";
        default:                                return "other";
    }
}

const char* severity_name(GLenum v) {
    switch (v) {
        case GL_DEBUG_SEVERITY_HIGH:   return "high";
        case GL_DEBUG_SEVERITY_MEDIUM: return "medium";
        case GL_DEBUG_SEVERITY_LOW:    return "low";
        default:                       return "info";
    }
}

// GLAD_API_PTR is __stdcall on Windows and empty everywhere else. Leaving it
// off builds fine on Linux and corrupts the stack on Windows, so it stays.
void GLAD_API_PTR debug_callback(GLenum source, GLenum type, GLuint id,
                                 GLenum severity, GLsizei /*length*/,
                                 const GLchar* message, const void* /*user*/) {
    // Drivers are chatty at notification level ("buffer will use video
    // memory"). Useful occasionally, noise by default.
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;

    std::fprintf(stderr, "[gl:%s] %s (%s, id=%u)\n  %s\n",
                 severity_name(severity), type_name(type), source_name(source),
                 id, message);
}

}  // namespace

void print_gl_info() {
    std::printf("[d1] GL vendor   : %s\n", glGetString(GL_VENDOR));
    std::printf("[d1] GL renderer : %s\n", glGetString(GL_RENDERER));
    std::printf("[d1] GL version  : %s\n", glGetString(GL_VERSION));
    std::printf("[d1] GLSL version: %s\n", glGetString(GL_SHADING_LANGUAGE_VERSION));
    std::fflush(stdout);
}

void enable_debug_output() {
    // glDebugMessageCallback is core in 4.3+. If the loader left it null, the
    // driver gave us an older context than we asked for — worth knowing.
    if (glDebugMessageCallback == nullptr) {
        std::fprintf(stderr, "[d1] KHR_debug unavailable — GL errors will be silent\n");
        return;
    }

    glEnable(GL_DEBUG_OUTPUT);
    // Synchronous means the callback fires on the call that caused it, so the
    // stack trace points at our bug. It is slower, and worth it every time.
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(debug_callback, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
    std::printf("[d1] GL debug output enabled\n");
    std::fflush(stdout);
}

}  // namespace d1::gfx
