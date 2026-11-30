# D1-Engine

A game engine library in C++20, built on SDL3 and OpenGL 4.6. It has 2D rendering, maths, input, audio, animation, entities, UI and developer tools, built from scratch rather than on top of another engine.

All the code was written by Claude Code; I directed the design, made the decisions and reviewed the work. I made it because I wanted to make my own game. I've since decided not to make the game, so this is the engine on its own. There are no stability promises: it may change or stop at any time.

## What's in it

Every type and function is documented in [REFERENCE.md](REFERENCE.md), with what it does, how it is used and the measurements behind it.

| Folder | What it does |
|---|---|
| `d1/core/` | Logging, asserts, clocks and fixed timestep, files, seeded random, slot maps, events, a debug console, a profiler, a lock-free ring buffer |
| `d1/math/` | Vectors, matrices, quaternions, transforms, double-precision world positions, shapes, intersections, closest points, easing, curves, tracks, noise |
| `d1/platform/` | The SDL3 boundary: window, keyboard / mouse / gamepad, action mapping, file watching, terminal input, audio device, Dear ImGui debug UI |
| `d1/gfx/` | GPU wrappers: buffers, vertex arrays, shaders with hot reload, textures, framebuffers, render state, meshes, materials, cameras and camera controllers, debug drawing |
| `d1/render2d/` | Sprite batching, texture atlases, fonts and text, anti-aliased shapes, tilemaps with autotiling, particles |
| `d1/anim/` | Tweens, timelines, sprite-sheet animation |
| `d1/audio/` | WAV loading, sounds, a mixer with buses, panning and distance, streamed music with crossfades |
| `d1/assets/` | Image loading, a registry with reference counting and hot reload |
| `d1/world/` | Entities, component storage, scenes, hierarchies, spatial queries, floating origin |
| `d1/ui/` | An immediate-mode game UI: menus, HUD, themes, layout, focus |
| `d1/game/` | The frame loop, a scene stack, save files and config |

Physics, 3D rendering and the rest were planned but are not built.

## Examples

`examples/` has one runnable program per system, 24 in all: from `01_window` and `03_math` through sprites, text, shapes, tilemaps, particles, UI and audio, to `20_game`, a small game made from all of them.

## Building

Linux, tested on Fedora with GCC and Clang:

```bash
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel clang libasan libubsan

cmake --preset debug && cmake --build --preset debug              # AddressSanitizer + UBSan
cmake --preset release && cmake --build --preset release
cmake --preset clang-debug && cmake --build --preset clang-debug  # second compiler

./build/debug/tests/d1_tests [substring]     # exit status = number of failed tests
./build/debug/examples/01_window/01_window
```

Windows (MSVC) is a target in the code (standard C++20 only, `std::filesystem` for paths), but it has never been built there.

Using it from another CMake project:

```cmake
add_subdirectory(../D1-Engine d1engine)
target_link_libraries(mygame PRIVATE d1)
```

## Design rules

### What "no engine" means here

**If it affects how a game looks or behaves, it is written here:** the renderer, shaders, maths, camera, scene, entities, collision, animation, game UI. Libraries are used only for plumbing: window, input and audio device access (SDL3), image and font decoding (stb), developer debug UI (Dear ImGui) and the GL loader (glad). There is no game engine, no rendering framework, no physics library and no maths library.

### The ImGui line

Dear ImGui is for **developer tools, never the shipped interface.** Anything a player sees (menus, HUD, buttons) is in `d1/ui/`, drawn with the engine's own renderer.

### Six architectural rules

1. **Dependencies point one direction only:** `core → math → platform → gfx → { render2d, render3d, physics, audio, anim } → assets → { world, ui } → ai → game`. `math` includes nothing; siblings never include each other.
2. **Float by default, double where the world is big.** `Vec*` / `Mat4` are float; `DVec*` / `DMat4` exist for large-world positions and are rebased to float before anything reaches the GPU.
3. **Reversed-Z depth with an infinite far plane** for all 3D.
4. **Gravity is a field function**, never a hardcoded −Y.
5. **Nothing in the engine assumes an art direction.** Shading, palette and style are the game's choice.
6. **Nothing outside `d1/platform/` may include an OS header.**

Conventions pinned by tests: right-handed, Y up, **−Z forward**, **column-major** matrices, `a * b` applies `b` first, a plane's signed distance is positive in front.

### Code style

C++ as *C with the four good bits*: RAII, operator overloading for maths, `std::vector` / `std::string`, and namespaces (`d1`, one sub-namespace per folder). C++20 only for designated initializers, `std::span`, `<bit>` and `<=>`. **No** inheritance hierarchies, exceptions, RTTI, template metaprogramming, concepts, ranges or coroutines. Every component's header opens with a plain-language note: what it does, why it exists, how it connects. If code can't be explained in a few plain sentences, it is the wrong code.

### Testing

An own test framework in `tests/` (about 170 lines): `D1_TEST`, `CHECK_*` keeps going, `REQUIRE_*` stops the test. Over 900 tests.

- Test what has a right answer that a picture can't check: guards, clamps, NaN paths, bounds, seams, and the numbers a measurement decided.
- The maths is proved numerically first (brute force or a second route) and then turned into tests.
- Every new test is made to fail once on purpose; one that can't fail is deleted.
- Mutation testing is aimed at guards and off-by-ones, about fifteen mutations per step.
- Known gap, accepted: a test that trips `D1_ASSERT` aborts the whole run (there are no death tests).

## Licence

MIT, see [LICENSE](LICENSE). Third-party code in `third_party/` keeps its own licence: Dear ImGui (MIT), stb (MIT or public domain), glad (generated code, free to use). The font in `assets/fonts/` comes with its notice file.
