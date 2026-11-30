// examples/01_window/main.cpp
//
// Step 1 — the skeleton.
//
// Opens a window with an OpenGL 4.6 core context, clears it to a solid
// colour, and exits on Esc or the close button.
//
// It looks trivial and it is the most valuable program in the project,
// because running it proves four separate things at once: the compiler works,
// CMake and Ninja produce a binary, the SDL3 headers match the installed
// runtime, and the GPU driver really does hand us a 4.6 core context.

#include "d1/gfx/gl_debug.h"
#include "d1/platform/window.h"

#include <glad/gl.h>

int main() {
    d1::Window window({ .title = "d1 - 01 window", .width = 1280, .height = 720 });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    while (!window.should_close()) {
        window.poll_events();

        glViewport(0, 0, window.width(), window.height());
        glClearColor(0.09f, 0.11f, 0.16f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        window.swap();
    }
    return 0;
}
