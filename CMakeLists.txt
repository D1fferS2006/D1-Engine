cmake_minimum_required(VERSION 3.24)
project(D1Engine LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Plain standard C++20, not GNU C++20. MSVC has no GCC extensions, so
# forbidding them here means Linux cannot quietly grow a dependency on them.
set(CMAKE_CXX_EXTENSIONS OFF)

# Handy for editors and clang-tidy; costs nothing.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(D1_SANITIZE "Enable address + undefined-behaviour sanitizers" OFF)

# ---------------------------------------------------------------------- SDL3
# find_package first: it is the portable path and the only one that works on
# Windows. pkg-config is the fallback for distributions that ship only a .pc.
find_package(SDL3 CONFIG QUIET)
if(SDL3_FOUND)
    set(D1_SDL3 SDL3::SDL3)
    message(STATUS "d1: SDL3 via find_package (${SDL3_VERSION})")
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL3_PC REQUIRED IMPORTED_TARGET sdl3)
    set(D1_SDL3 PkgConfig::SDL3_PC)
    message(STATUS "d1: SDL3 via pkg-config (${SDL3_PC_VERSION})")
endif()

# ----------------------------------------------------------------- glad (GL)
# Generated once and committed, so the build never downloads anything.
add_library(glad STATIC third_party/glad/src/gl.c)
target_include_directories(glad PUBLIC third_party/glad/include)

# ---------------------------------------------- stb (fonts at 12, images at 19)
# Vendored from upstream master and read before it landed. One
# header plus the three-line translation unit that instantiates it, built as
# its own target so our warning set does not apply to code we did not write.
#
# `master` rather than the v1.26 tag deliberately: both call themselves 1.26,
# but master carries a null-buffer crash guard and replaces several exact
# float == 0.0 comparisons with an epsilon. Taken from master rather than a tagged
# version, since stb rarely cuts releases.
#
# stb_image joined it at step 19, built into the same target for the same
# reason. It is compiled with three formats rather than nine and with no FILE
# support at all; stb_image.cpp says why, at each switch.
add_library(stb STATIC
    third_party/stb/stb_truetype.cpp
    third_party/stb/stb_image.cpp)
target_include_directories(stb PUBLIC third_party)

# -------------------------------------------------------- Dear ImGui (dev UI)
# Vendored at v1.92.9b, read before it landed. Everything here
# is upstream and untouched except imconfig.h, which is ours; upstream's is kept
# beside it as imconfig.h.original so the two can be compared at the next
# update. Developer tools only: anything a player sees is d1/ui/, drawn by us.
#
# Its own warnings are not our business, same as glad, so the engine's warning
# set below is not applied to this target.
add_library(imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_sdl3.cpp
    third_party/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC third_party/imgui third_party/imgui/backends)
target_link_libraries(imgui PUBLIC ${D1_SDL3} glad)

# ------------------------------------------------------------- the engine: d1
# CONFIGURE_DEPENDS makes the build re-glob when files appear, which matters in
# a project that gains new files constantly.
file(GLOB_RECURSE D1_SOURCES CONFIGURE_DEPENDS "d1/*.cpp")
add_library(d1 STATIC ${D1_SOURCES})

# The repo root is the include root, so every include reads "d1/<area>/<file>.h"
# whether it comes from inside the engine or from a game linking it.
target_include_directories(d1 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(d1 PUBLIC ${D1_SDL3} glad imgui stb)

# The warning set, applied to every target we wrote — and not to
# third_party/glad, which we did not write and do not want to hear about.
#
# It is applied per target rather than inherited from d1, for two reasons.
# Most of this engine is headers, and a header is only ever compiled inside
# whatever includes it: flags on d1 alone would cover its seven .cpp files and
# miss the entire math library, which is the part that does the arithmetic
# -Wdouble-promotion is about. And CMake appends a linked library's INTERFACE
# options *after* a target's own, so a PUBLIC -Wdouble-promotion on d1 cannot
# be switched off again by the target that needs to — the enable would win.
#
# d1_example() exists so that adding an example cannot quietly skip any of it.
if(MSVC)
    # /W4 already covers shadowing (C4456-C4459). There is no MSVC equivalent
    # of -Wdouble-promotion, so that rule is enforced on GCC and Clang only.
    set(D1_WARNINGS /W4)
else()
    set(D1_WARNINGS
        -Wall -Wextra -Wpedantic
        # Architecture rule 2 says float by default, double only where the
        # world is big. Until now that held because nobody forgot; this makes
        # it hold because the compiler says so.
        -Wdouble-promotion
        # A shadowed name is either a bug or something that reads as one.
        -Wshadow)
endif()

target_compile_options(d1 PRIVATE ${D1_WARNINGS})

# Where core/file.h's asset_path() looks. Baked in so that a running program
# reads the shaders in this working tree rather than a copy of them, which is
# what makes hot reload work at all. A shipped game overrides it at startup
# with set_asset_root(); see the note in d1/core/file.h.
target_compile_definitions(d1 PRIVATE "D1_ASSET_ROOT=\"${CMAKE_CURRENT_SOURCE_DIR}/assets\"")

if(MSVC)
    # /Zc:preprocessor selects MSVC's standards-conforming preprocessor. Without
    # it, __VA_OPT__ (used by D1_CHECK in core/assert.h) does not work. This one
    # really is PUBLIC: anything including our headers needs it too.
    target_compile_options(d1 PUBLIC /Zc:preprocessor)
endif()

function(d1_example name)
    add_executable(${name} main.cpp)
    target_link_libraries(${name} PRIVATE d1)
    target_compile_options(${name} PRIVATE ${D1_WARNINGS})
endfunction()

# Sanitizers are PUBLIC: they have to be applied to everything that links d1,
# or the runtime checks disagree across the binary and it crashes on startup.
if(D1_SANITIZE)
    if(MSVC)
        target_compile_options(d1 PUBLIC /fsanitize=address)
    else()
        # float-cast-overflow is not in -fsanitize=undefined on GCC and is asked
        # for by name. It catches converting a floating-point value that does
        # not fit into the integer type — which on x86-64 quietly returns
        # LLONG_MIN rather than misbehaving visibly, so it is exactly the kind
        # of undefined behaviour that survives every test and every eyeball.
        # Added at step 14, where a clamp guarding one such cast could not
        # otherwise be shown to be load-bearing.
        #
        # -fno-sanitize-recover matters as much as the checks do. By default
        # UBSan *prints* and carries on, so a run that reports undefined
        # behaviour still exits 0 — which means the test suite passes, the
        # build is called clean, and the report scrolls past unread. Address
        # Sanitizer aborts; this makes the other one behave the same way.
        target_compile_options(d1 PUBLIC -fsanitize=address,undefined,float-cast-overflow
                                         -fno-sanitize-recover=undefined,float-cast-overflow
                                         -fno-omit-frame-pointer)
        target_link_options(d1 PUBLIC -fsanitize=address,undefined,float-cast-overflow
                                      -fno-sanitize-recover=undefined,float-cast-overflow)
    endif()
endif()

# ------------------------------------------------------------------- examples
add_subdirectory(examples/01_window)
add_subdirectory(examples/02_core)
add_subdirectory(examples/03_math)
add_subdirectory(examples/04_triangle)
add_subdirectory(examples/05_geometry)
add_subdirectory(examples/05_texture)
add_subdirectory(examples/06_input)
add_subdirectory(examples/07_camera)
add_subdirectory(examples/07_camera_modes)
add_subdirectory(examples/08_debug)
add_subdirectory(examples/09_entities)
add_subdirectory(examples/10_hierarchy)
add_subdirectory(examples/10_spatial)
add_subdirectory(examples/10_bigworld)
add_subdirectory(examples/11_sprites)
add_subdirectory(examples/12_text)
add_subdirectory(examples/13_shapes)
add_subdirectory(examples/14_animation)
add_subdirectory(examples/15_tilemap)
add_subdirectory(examples/16_particles)
add_subdirectory(examples/17_ui)
add_subdirectory(examples/18_audio)
add_subdirectory(examples/19_assets)
add_subdirectory(examples/20_game)

# ---------------------------------------------------------------------- tests
# One binary, built by default so tests cannot quietly stop compiling:
#   ./build/debug/tests/d1_tests
add_subdirectory(tests)
