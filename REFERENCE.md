# d1 — Reference

Every type and function in the engine, grouped by folder, with what it does and how it is used.

**This file exists so that working in another project never means reading engine source to find something.** If you are wondering whether `d1` already does a thing, the answer is here.

Rules that keep it honest:

- **A component is not done until its entry here exists, in the same commit as the code.** A reference that has drifted is worse than no reference, because it is trusted.
- The header comment at the top of each file is the long explanation — *why* it exists and how it fits. This file is the short one: what to call, and what you get back.
- Entries appear only for code that exists. Planned systems are not listed anywhere; only what exists is.

## Using d1 from another project

```cmake
add_subdirectory(../D1-Engine d1engine)
target_link_libraries(mygame PRIVATE d1)
```

```cpp
#include "d1/core/log.h"   // include path always mirrors the folder
d1::log_info("hello");     // everything lives in namespace d1
```

## Where do I find…?

| I want to… | Look at |
|---|---|
| Print something, or route debug output | [`core/log.h`](#corelogh) |
| Stop immediately on an impossible condition | [`core/assert.h`](#coreasserth) |
| Measure time, or run physics at a fixed rate | [`core/clock.h`](#coreclockh) |
| Read or write a whole file | [`core/file.h`](#corefileh) |
| Random numbers I can reproduce exactly | [`core/random.h`](#corerandomh) |
| Refer to an object that might get deleted | [`core/slot_map.h`](#coreslot_maph) |
| Type commands at a running game | [`core/console.h`](#coreconsoleh) |
| Find out which part of a frame is slow | [`core/profiler.h`](#coreprofilerh) |
| Let systems react to something without knowing each other | [`core/event.h`](#coreeventh) |
| Hand data between two threads without either one waiting | [`core/spsc_ring.h`](#corespsc_ringh) |
| Do arithmetic on a number — clamp, wrap, remap, smooth | [`math/scalar.h`](#mathscalarh) |
| Work with a position, direction or colour | [`math/vec.h`](#mathvech) |
| Represent or blend a rotation | [`math/quat.h`](#mathquath) |
| Build a transform, a camera or a projection | [`math/mat.h`](#mathmath) |
| Keep position, rotation and scale together | [`math/transform.h`](#mathtransformh) |
| Place something in a world too big for floats | [`math/dvec.h`](#mathdvech) |
| Describe a box, sphere, ray, capsule or camera frustum | [`math/shapes.h`](#mathshapesh) |
| Find the nearest point on a shape, or how far away it is | [`math/closest_point.h`](#mathclosest_pointh) |
| Cast a ray, test two shapes, or cull against a camera | [`math/intersect.h`](#mathintersecth) |
| Make an animation start or stop gently | [`math/easing.h`](#matheasingh) |
| Move something smoothly along a path | [`math/curve.h`](#mathcurveh) |
| Generate terrain, clouds, or anything procedural | [`math/noise.h`](#mathnoiseh) |
| Open a window and get an OpenGL context | [`platform/window.h`](#platformwindowh) |
| Read the keyboard, mouse or a gamepad | [`platform/input.h`](#platforminputh) |
| Let one action mean a key *or* a pad button | [`platform/action_map.h`](#platformaction_maph) |
| Notice that a file on disk has changed | [`platform/file_watch.h`](#platformfile_watchh) |
| Type console commands at the terminal | [`platform/terminal.h`](#platformterminalh) |
| Make a sound, place it in the world, or play music | [`platform/audio_device.h`](#platformaudio_deviceh) |
| Put a slider, a plot or a stats panel on screen while developing | [`platform/debug_ui.h`](#platformdebug_uih) |
| Draw thousands of sprites in one draw call | [`render2d/sprite_batch.h`](#render2dsprite_batchh) |
| Use cell 7 of a sprite sheet | [`render2d/texture_atlas.h`](#render2dtexture_atlash) |
| Turn a .ttf into glyph bitmaps and metrics | [`render2d/font.h`](#render2dfonth) |
| Keep every glyph in one texture, filled on demand | [`render2d/glyph_atlas.h`](#render2dglyph_atlash) |
| Put a string on screen, wrapped and aligned | [`render2d/text.h`](#render2dtexth) |
| Draw a circle, line, rectangle or polygon, crisp at any zoom | [`render2d/shape_renderer.h`](#render2dshape_rendererh) |
| Build a level out of tiles, and draw only what is on screen | [`render2d/tilemap.h`](#render2dtilemaph) |
| Make fire, smoke, sparks, rain or an explosion | [`render2d/particles2d.h`](#render2dparticles2dh) |
| Put a menu, a HUD or an options screen in front of a player | [`ui/context.h`](#uicontexth) |
| Restyle every widget at once | [`ui/theme.h`](#uithemeh) |
| Place rectangles, anchor a panel, or move a focus | [`ui/layout.h`](#uilayouth) |
| Describe a value over a lifetime — fade in, peak, fade out | [`math/track.h`](#mathtrackh) |
| Make a tile pick its own corners and edges from its neighbours | [`render2d/tilemap.h`](#render2dtilemaph) |
| Move a number from here to there over time | [`anim/tween.h`](#animtweenh) |
| Arrange several of those in sequence, with callbacks | [`anim/timeline.h`](#animtimelineh) |
| Play a sprite sheet as an animation | [`anim/animator2d.h`](#animanimator2dh) |
| Name a thing in the world, safely, across its death | [`world/entity.h`](#worldentityh) |
| Hold every component of one type, packed | [`world/component_store.h`](#worldcomponent_storeh) |
| Spawn things, give them components, walk them | [`world/scene.h`](#worldsceneh) |
| Attach one entity to another so it moves with it | [`world/hierarchy.h`](#worldhierarchyh) |
| Find what is near a point, or what a camera can see | [`world/spatial.h`](#worldspatialh) |
| Build a world too big for a float | [`world/floating_origin.h`](#worldfloating_originh) |
| Find where a shader or texture lives | [`core/file.h`](#corefileh) |
| Compile a shader, set its uniforms, hot reload it | [`gfx/shader.h`](#gfxshaderh) |
| Put vertices or indices on the GPU | [`gfx/buffer.h`](#gfxbufferh) |
| Say what is in a vertex, and draw with indices | [`gfx/vertex_array.h`](#gfxvertex_arrayh) |
| Draw a shape without minding its buffers | [`gfx/mesh.h`](#gfxmeshh) |
| Look at the scene from somewhere, and pick what is under the cursor | [`gfx/camera.h`](#gfxcamerah) |
| Fly, walk or orbit that camera around | [`gfx/camera_controller.h`](#gfxcamera_controllerh) |
| See a bounding box, a ray or a frustum that is otherwise invisible | [`gfx/debug_draw.h`](#gfxdebug_drawh) |
| Keep a shader, its values and its textures together | [`gfx/material.h`](#gfxmaterialh) |
| Put an image on the GPU and sample it | [`gfx/texture.h`](#gfxtextureh) |
| Draw into a texture instead of the window | [`gfx/framebuffer.h`](#gfxframebufferh) |
| Set depth, culling and blending for a draw | [`gfx/render_state.h`](#gfxrender_stateh) |
| Set up the depth buffer the way the engine expects | [`gfx/depth.h`](#gfxdepthh) |
| Find out why OpenGL is misbehaving | [`gfx/gl_debug.h`](#gfxgl_debugh) |
| Load a PNG, JPEG or BMP into pixels | [`assets/image.h`](#assetsimageh) |
| Load a thing once and hot reload it when the file changes | [`assets/registry.h`](#assetsregistryh) |
| Get one registry per asset type, already wired up | [`assets/library.h`](#assetslibraryh) |
| Read a WAV file, or decode its samples to float | [`audio/wav.h`](#audiowavh) |
| Keep a short sound in memory, generated or loaded | [`audio/sound.h`](#audiosoundh) |
| Mix voices, buses, panning and distance | [`audio/mixer.h`](#audiomixerh) |
| Stream a long track off the disk, and crossfade it | [`audio/music.h`](#audiomusich) |
| Run a game's frame without writing the loop | [`game/app.h`](#gameapph) |
| Keep menus, gameplay and a pause screen apart | [`game/scene_stack.h`](#gamescene_stackh) |
| Write a save file and read it back | [`game/save_file.h`](#gamesave_fileh) |
| Keep settings that survive a restart | [`game/config.h`](#gameconfigh) |
| Write a test for something with a right answer | [`tests/test.h`](#teststesth) |

---

# core

Foundations. Depends on nothing.

## `core/log.h`

Four-level logging with compile-time-checked format strings.

| | |
|---|---|
| `log_trace(fmt, ...)` | Quietest level. Detail you want only when hunting something |
| `log_info(fmt, ...)` | Normal operation |
| `log_warn(fmt, ...)` | Something is off but recoverable. Goes to stderr |
| `log_error(fmt, ...)` | Something failed. Goes to stderr |
| `log_message(level, text)` | The one function that actually writes. The four above format, then call it |
| `log_set_min_level(level)` | Anything below this is dropped before it is even formatted |
| `log_min_level()` | Current threshold |
| `log_set_colour(bool)` | ANSI colour, on by default. Turn off when piping to a file |
| `enum class LogLevel` | `Trace` `Info` `Warn` `Error` `Off` |

```cpp
d1::log_info("loaded {} meshes in {:.1f} ms", count, ms);
d1::log_set_min_level(d1::LogLevel::Warn);   // quiet everything below warnings
```

Format strings are checked at compile time — a mismatch between the braces and the arguments is a build error, not a surprise at runtime. Every message is flushed, so ordering is never a lie.

## `core/assert.h`

| | |
|---|---|
| `D1_CHECK(cond)` / `D1_CHECK(cond, fmt, ...)` | Always active, release builds included |
| `D1_ASSERT(cond)` / `D1_ASSERT(cond, fmt, ...)` | Compiled out entirely in release |

Both print the condition, the optional message, the file and the line, then abort.

```cpp
D1_ASSERT(index < count, "index {} past end {}", index, count);
D1_CHECK(ptr != nullptr);   // survives into release
```

Use `D1_ASSERT` by default. Use `D1_CHECK` where being wrong is worse than being slow.

## `core/clock.h`

| | |
|---|---|
| `now_seconds()` | Monotonic seconds from an arbitrary origin. Only differences mean anything |
| `Clock` | A stopwatch |
| `Clock::elapsed()` | Seconds since construction or the last reset |
| `Clock::reset()` | Start again from now |
| `Clock::restart()` | Returns `elapsed()`, then resets |
| `FrameTimer` | Frame timing plus the fixed-timestep accumulator |
| `FrameTimer::FrameTimer(fixed_dt)` | Defaults to `1.0/60.0` |
| `FrameTimer::begin_frame()` | Call once at the top of each frame |
| `FrameTimer::delta()` | Real seconds since the last frame, clamped to 0.25 |
| `FrameTimer::total()` | Seconds since construction |
| `FrameTimer::fps()` | Averaged over about half a second |
| `FrameTimer::step_fixed()` | Call in a `while`. True while another fixed step is owed |
| `FrameTimer::fixed_dt()` | The step size |
| `FrameTimer::alpha()` | 0..1, how far between simulation steps we are. For interpolated rendering |

```cpp
d1::FrameTimer timer(1.0 / 60.0);
while (running) {
    timer.begin_frame();
    while (timer.step_fixed()) world.update(timer.fixed_dt());
    render(timer.alpha());
}
```

The clamp on `delta()` is deliberate: a long stall must not turn into fifty catch-up steps that stall you further.

## `core/file.h`

| | |
|---|---|
| `read_text_file(path)` | `std::optional<std::string>` |
| `read_binary_file(path)` | `std::optional<std::vector<std::byte>>` |
| `write_text_file(path, text)` | `bool` |
| `write_text_file_atomic(path, text)` | `bool` — the file is the old contents or the new ones, never half of each |

Empty or `false` means it did not work, and the reason is already logged. Paths are `std::filesystem::path`, so Windows needs no separate code. Always opened in binary mode, so line endings are never rewritten underneath you.

**`write_text_file_atomic` writes a sibling `.tmp` and renames it over the target**, which `std::filesystem::rename` performs as one step on both platforms. A save file written in place is destroyed by anything that interrupts the write — a crash, a power cut, a full disk — and the player loses the game rather than the last few seconds of it. The temporary sits in the same directory on purpose: a rename across filesystems is a copy, and a copy is not atomic. Added at step 20b, for [`game/save_file.h`](#gamesave_fileh).

```cpp
if (auto src = d1::read_text_file("assets/shaders/basic.vert")) {
    compile(*src);
}
```

Assets are found through the asset root rather than by writing paths out:

| | |
|---|---|
| `asset_path(relative)` | `asset_root() / relative`. The normal way to name a shader, texture or font |
| `asset_root()` | The folder assets are read from |
| `set_asset_root(path)` | Move it. A shipped game calls this once at startup |
| `asset_label(path)` | `"shaders/flat.vert"` rather than the whole absolute path, for error messages. Lexical only — touches no disk |

```cpp
auto shader = d1::gfx::Shader::from_files(d1::asset_path("shaders/flat.vert"),
                                          d1::asset_path("shaders/flat.frag"));
```

The default root is baked in at build time and points at this repository's `assets/`, which is what makes hot reload work — the running program reads the same file your editor saves, not a copy of it.

## `core/random.h`

| | |
|---|---|
| `Random(seed)` | PCG32. Defaults to a fixed seed |
| `seed_with(seed)` | Restart the sequence |
| `next_u32()` | Raw 32 bits |
| `next_float()` / `next_double()` | `[0, 1)` |
| `range(lo, hi)` | Float in `[lo, hi)` |
| `range_int(lo, hi)` | Int, **inclusive at both ends** |
| `chance(p)` | True with probability `p` (0..1) |

```cpp
d1::Random rng(12345);
int damage = rng.range_int(8, 12);
if (rng.chance(0.25f)) spawn_bonus();
```

PCG32 rather than `std::mt19937` because the standard generators are not guaranteed to give the same sequence across compilers. Here, one seed means one sequence, everywhere — which is what turns "it only crashes sometimes" into a bug you can reproduce.

## `core/console.h`

Type commands at a running game; it answers. The alternative is recompiling.

| | |
|---|---|
| `Console::add_command(name, help, handler, user)` | Registering an existing name **replaces** it |
| `Console::remove_command(name)` | |
| `Console::run(line)` | Parses and dispatches. **False means the command was unknown** |
| `Console::print(text)` · `clear()` | Output is capped at `max_output_lines` |
| `Console::set_echo_to_log(on)` · `echo_to_log()` | Mirror every printed line to the log as well. **Off by default** |
| `Console::lines()` · `commands()` · `history()` | |
| `Console::recall(direction)` · `reset_recall()` | -1 older, +1 newer. Past the newest gives `""` back |
| `Console::complete(prefix)` | Longest shared prefix, for tab |
| `Console::split(line)` | The parser, exposed because it is the part worth testing |
| `using ConsoleCommand` | `void (*)(void* user, int argc, const char* const* argv)` |
| `struct ConsoleEntry` | `name` `help` `run` `user` |

```cpp
void cmd_teleport(void* user, int argc, const char* const* argv) {
    Game& game = *static_cast<Game*>(user);
    if (argc < 4) { game.console.print("teleport <x> <y> <z>"); return; }
    game.player = { std::strtof(argv[1], nullptr), std::strtof(argv[2], nullptr),
                    std::strtof(argv[3], nullptr) };
}

console.add_command("teleport", "teleport <x> <y> <z>", &cmd_teleport, &game);
```

**Commands are plain function pointers with a `void* user`**, the same shape as `Window::set_event_hook`. `std::function` and templates would be friendlier and are exactly what [the code style](README.md#code-style) bans; a `void*` costs one cast at the top of each handler.

`argv[0]` is the command name, as in `main()`, so one handler shared by two names can tell which it was called as. Names are matched **case-insensitively**.

Arguments split on whitespace, and double quotes keep spaces together: `say "hello there" 3` gives three arguments. An empty `""` is a real argument — a handler counting `argc` must see it, or clearing a string value becomes impossible to type. An unclosed quote takes the rest of the line rather than dropping it.

`help` and `clear` are registered by the constructor. A console whose commands cannot be listed is one you have to read the source to use.

**No ImGui and no window**, so all of the above is tested without a context. Drawing it is `ConsoleWindow` in [`platform/debug_ui.h`](#platformdebug_uih).

**`set_echo_to_log(true)` puts the console in the terminal.** Every line `print()` adds to the buffer also goes out through [`core/log.h`](#corelogh) — including the `> command` echo, since `run()` prints that too. It is a mirror and not a move: `lines()` returns the same thing either way. Pair it with [`platform/TerminalInput`](#platformterminalh) and the console works with no window in front of you: output comes out, commands go in.

The echo goes through `log_message()` rather than `log_info()`, deliberately. Console output is *data*, and handing data to a formatter as its format string is a crash waiting for the first line containing a brace — which `help` prints.

## `core/profiler.h`

Times named pieces of a frame, nested, and tells you afterwards where the frame went.

| | |
|---|---|
| `D1_PROFILE(profiler, "name")` | Times from here to the closing brace. RAII, so an early return cannot skip it |
| `Profiler::begin_frame()` · `end_frame()` | Once each. `end_frame` closes anything left open |
| `Profiler::push(name)` · `pop()` | What the macro calls. Prefer the macro |
| `Profiler::scopes()` | This frame's scopes, in the order first entered |
| `Profiler::frame_ms()` | The last completed frame |
| `Profiler::history()` · `history_cursor()` | A rolling window of frame times, for a plot |
| `Profiler::set_enabled(b)` · `enabled()` | Off, push and pop cost a branch and record nothing |
| `Profiler::has_open_scopes()` | Should never be true between frames |
| `struct ProfileScope` | `name` `depth` `calls` `inclusive_ms` `child_ms` · `self_ms()` |
| `class ProfileTimer` | The RAII type behind the macro |

```cpp
profiler.begin_frame();
{
    D1_PROFILE(profiler, "physics");
    step_the_world();          // anything nested gets its own scope
}
profiler.end_frame();
```

**Sort by `self_ms()`, not `inclusive_ms`.** Inclusive time contains everything nested inside, so every outer scope looks equally guilty and the list says nothing. Self times **partition the frame** — they add up to the whole — so the largest genuinely is the biggest single cost. That property was proven arithmetically before this was written, including twenty levels deep.

A scope entered twice in a frame **accumulates** rather than appearing twice, which is what makes a scope inside a loop readable. `calls` says how many times.

**The profiler is passed in, not global.** A global would be shorter and would also mean two can never exist, which a test and a headless tool both want.

**No ImGui and no window** — this is the measuring. Drawing it is `ProfilerWindow` in [`platform/debug_ui.h`](#platformdebug_uih). It is not a sampling profiler and knows nothing about functions you did not name; for a hot loop inside one of your scopes, use `perf`.

`pop()` deliberately ignores `enabled()` and checks only whether a scope is open. Switching profiling off is something a console command does, mid-frame, with scopes already on the stack — if `pop()` refused to run while disabled they would never come off, and `end_frame()` would spin forever closing them. Found by a mutation that hung instead of failing.

## `core/slot_map.h`

Storage that hands out handles instead of pointers, so a reference to a deleted object reports that it is gone rather than pointing at whatever reused the memory.

| | |
|---|---|
| `struct Handle` | `index` + `generation`. A default-constructed one is always invalid |
| `Handle::valid()` | False for a default handle |
| `SlotMap<T>::insert(value)` | Returns a `Handle` |
| `SlotMap<T>::remove(handle)` | `bool`. Bumps the slot's generation, invalidating every existing handle to it |
| `SlotMap<T>::get(handle)` | `T*`, or **nullptr if the handle is stale** |
| `SlotMap<T>::contains(handle)` | `bool` |
| `SlotMap<T>::size()` / `empty()` / `clear()` | |
| `SlotMap<T>::for_each(fn)` | Visits every live item as `fn(Handle, T&)`, or `fn(Handle, const T&)` on a const one |

```cpp
d1::SlotMap<Enemy> enemies;
d1::Handle goblin = enemies.insert(Enemy{...});

enemies.remove(goblin);
if (Enemy* e = enemies.get(goblin)) { /* not reached */ }
// get() returns nullptr even after the slot is reused by something else.
```

This is the backbone of entities and assets — [`assets/registry.h`](#assetsregistryh) stores every loaded asset in one, which is where its generation comes from. Prefer a `Handle` to a raw pointer anywhere the target might outlive its owner's interest in it.

## `core/event.h`

| | |
|---|---|
| `Event<Args...>` | A list of callbacks |
| `Event<Args...>::Callback` | `std::function<void(Args...)>` — what `subscribe` takes |
| `subscribe(callback)` | Returns a `Handle` |
| `unsubscribe(handle)` | `bool` |
| `emit(args...)` | Calls every listener |
| `listener_count()` / `clear()` | |

```cpp
d1::Event<int, const std::string&> on_damage;
auto h = on_damage.subscribe([](int amount, const std::string& who) {
    d1::log_info("{} took {}", who, amount);
});
on_damage.emit(35, "troll");
on_damage.unsubscribe(h);
```

**Limitation:** subscribing or unsubscribing from inside a callback while `emit()` is running is not safe yet.

---

## `core/spsc_ring.h`

A queue that one thread writes and one other thread reads, where neither ever waits for the other. Header-only, allocation-free after construction.

| | |
|---|---|
| `SpscRing<T>(capacity)` | `T` must be trivially copyable |
| `capacity()` | One less than the allocation, and rounded up to a power of two |
| `write(src, count)` | **Producer only.** How many fitted |
| `read(dst, count)` | **Consumer only.** How many there were |
| `skip(count)` | **Consumer only.** Discards without copying |
| `size()` · `space()` · `empty()` · `full()` | True only at the instant asked |
| `clear()` · `reset(capacity)` | **Only when neither end is running** |

```cpp
d1::SpscRing<float> ring(8192);
ring.write(samples, 512);   // on the producing thread
ring.read(block, 512);      // on the consuming thread
```

**Exactly one thread on each end.** That restriction is not a simplification, it is the reason this is thirty lines: with one writer and one reader, each side owns one counter and only ever reads the other's, so no two threads write the same thing and there is nothing to lock. Two producers need a completely different and much more delicate structure — make a second ring instead.

**This exists because a lock was measured and rejected.** Taking and releasing SDL's audio lock on the game thread cost 0.095 µs on average, 0.101 µs at the 99th percentile, and **839 µs at worst** on the real device — the worst case being arriving just as a callback starts and waiting for all of it. A push here cost 0.043 µs and 14.6 µs at worst, and that worst case is the operating system pausing the measuring thread. A frame at 60 fps is 16,667 µs, so the average is noise and the tail is a dropped frame.

**It is full one item short of capacity.** A ring that let the write counter catch the read counter exactly could not tell completely full from completely empty, so one slot is always free: ask for 8192 and 8191 is what fits.

**The counters are allowed to overflow.** They are monotonic and masked on use, and the distance between two of them stays correct across the wrap — which is only true because the buffer length is a power of two, and is why the constructor rounds.

**`clear()` and `reset()` cannot be made safe while the other end runs**, because there is no way to move both counters at once. `reset()` exists only because a ring cannot be assigned — an atomic has no copy — so an owner that learns its size late resizes rather than replaces.

**Two things use it, in opposite directions**: [`MusicStream`](#audiomusich) hands decoded samples from the game thread to the audio thread, and [`AudioDevice`](#platformaudio_deviceh) hands commands the other way and copies finished output back for drawing.

---

# math

Vectors, matrices, quaternions and the arithmetic around them. **Includes nothing** — not even `core` — which is what lets every other folder depend on it freely.

Header-only. There are no `.cpp` files here: nearly everything is a few lines, and the maths is called often enough that being inlined matters more than compile time.

**Four conventions, decided once.** Everything else follows from them.

| | |
|---|---|
| **Right-handed, Y up, −Z forward** | What OpenGL uses and what glTF assumes, so a loaded model needs no axis flip |
| **Column-major matrices** | What GLSL uses, so `data(m)` goes straight to `glUniformMatrix4fv` with no transpose |
| **`a * b` applies `b` first** | For matrices and quaternions alike. An MVP is `projection * view * model` |
| **Float by default** | The `D*` types exist for world positions in large worlds, and nothing else |

## `math/scalar.h`

Constants and the small numeric helpers. `float` unless noted; `clamp`, `lerp`, `min`, `max`, `saturate` and `square` also have `double` overloads.

| | |
|---|---|
| `pi` · `tau` · `half_pi` · `epsilon` | `tau` is a full turn. `epsilon` is `1e-6f` |
| `pi_d` · `tau_d` · `epsilon_d` | The double versions; `epsilon_d` is `1e-12` |
| `radians(deg)` / `degrees(rad)` | Conversion both ways |
| `min` · `max` · `clamp(v, lo, hi)` · `saturate(v)` | `saturate` is clamp to 0..1 |
| `lerp(a, b, t)` | Returns **exactly** `b` at `t == 1` |
| `inverse_lerp(a, b, value)` | Which `t` gives this value. Returns 0 for a zero-width range |
| `remap(v, from_lo, from_hi, to_lo, to_hi)` | One range into another |
| `smoothstep(edge0, edge1, x)` | A 0..1 ramp that is flat at both ends |
| `wrap(value, lo, hi)` | Into `[lo, hi)`, **correct for negatives** — `wrap(-10, 0, 360)` is 350 |
| `angle_difference(from, to)` | Shortest signed turn in radians, always −pi..pi |
| `move_toward(current, target, max_delta)` | Constant speed, lands exactly, never overshoots |
| `damp(current, target, half_life, dt)` | **Frame-rate independent** smoothing — see below |
| `nearly_equal(a, b, tol)` · `nearly_zero(a, tol)` | Tolerance defaults to `epsilon` |
| `sign(v)` · `square(v)` | `sign(0)` is 0 |

```cpp
camera_x = d1::damp(camera_x, player_x, 0.25f, dt);   // half the gap every 0.25 s
angle    = d1::wrap(angle + turn, 0.0f, d1::tau);
```

**Why `damp` takes a half-life.** The usual `value += (target - value) * 0.1f` moves a tenth of the way *per frame*, so it converges more than twice as fast at 240 fps as at 30 and the game feels different on different hardware. A half-life — the time for the remaining distance to halve — is a real quantity that does not depend on frame rate. `examples/03_math` prints both, side by side.

## `math/vec.h`

`Vec2`, `Vec3`, `Vec4`. Plain aggregates of public floats, so all three forms work:

```cpp
d1::Vec3 a{1.0f, 2.0f, 3.0f};
d1::Vec3 b{.x = 1.0f, .z = 3.0f};   // unnamed fields stay 0
d1::Vec3 c{};                        // zero
```

**Operations are free functions with GLSL's names** — `length(v)`, `dot(a, b)`, `normalize(v)` rather than `v.length()`. Half of this maths gets written twice, once here and once in a shader; keeping the spellings identical means a line moves between the two without being rewritten.

| | |
|---|---|
| `+` `-` `*` `/`, and the `+=` family | Componentwise. `v * s` and `s * v` both work |
| `-v` · `v[i]` | Index 0..3 maps to x, y, z, w |
| `dot(a, b)` | All three sizes |
| `length(v)` · `length_squared(v)` | **Prefer squared when only comparing** — no square root |
| `distance(a, b)` · `distance_squared(a, b)` | |
| `normalize(v)` | Returns **zero** for a zero-length vector, never NaN |
| `is_normalized(v, tol)` | |
| `cross(Vec3, Vec3)` | Perpendicular to both |
| `cross(Vec2, Vec2)` | The scalar a 3D cross would put in z — sign gives winding |
| `perpendicular(Vec2)` | Turned 90° counter-clockwise |
| `lerp(a, b, t)` | |
| `angle_between(a, b)` | Radians, 0..pi. Clamps first, so no NaN from rounding |
| `signed_angle(Vec2, Vec2)` | −pi..pi, positive counter-clockwise |
| `project(v, onto)` · `reject(v, onto)` | The part along, and the part left over |
| `reflect(incident, normal)` | A bounce. `normal` must be normalized |
| `refract(incident, normal, eta)` | Zero vector on total internal reflection, as in GLSL |
| `min` · `max` · `clamp` · `abs` | Componentwise |
| `max_component(v)` · `min_component(v)` | |
| `clamp_length(v, max)` | Caps speed without changing direction |
| `move_toward(a, b, max_delta)` · `damp(a, b, half_life, dt)` | As the scalar versions |
| `nearly_equal(a, b, tol)` | Use this, not `==`, after any calculation |
| `xy(v)` · `xyz(v)` · `vec3(v2, z)` · `vec4(v3, w)` | Shrinking and growing |
| `splat2/3/4(s)` | The same value in every component |
| `axis::right` `left` `up` `down` `forward` `back` `zero` `one` | 3D. **`forward` is −Z** |
| `axis2::right` `left` `up` `down` `zero` `one` | 2D. `+Y` is up |

`operator==` is exact, and so is almost never what you want after a calculation — `nearly_equal` is. All three types have a `std::formatter`, so `log_info("at {}", position)` works.

## `math/quat.h`

`Quat` — a rotation, stored `x, y, z, w` with the **scalar last**, matching glTF and every GPU convention. A default `Quat` is the identity.

| | |
|---|---|
| `quat_identity` | The rotation that does nothing |
| `a * b` | Compose: **`b` happens first** |
| `+` `-` `*` by a scalar, `dot`, `length`, `length_squared` | The underlying four-number arithmetic |
| `normalize(q)` | Identity for a degenerate quaternion |
| `conjugate(q)` | The opposite rotation, for a unit quaternion. Four sign flips |
| `inverse(q)` | The opposite rotation, **normalizing first** — see below |
| `quat_from_axis_angle(axis, radians)` | `axis` must be normalized |
| `quat_from_axis_x/y/z(radians)` | |
| `quat_from_euler(pitch, yaw, roll)` · `quat_from_euler(Vec3)` | Radians. Yaw, then pitch, then roll |
| `quat_to_euler(q)` | `Vec3{pitch, yaw, roll}`, undoing exactly that convention |
| `quat_from_to(from, to)` | Shortest rotation between two directions. Handles exactly-opposite |
| `quat_look_rotation(direction, up)` | Face a direction, stay upright |
| `rotate(q, v)` | Turn a vector. **Needs a unit quaternion** |
| `forward_of(q)` · `right_of(q)` · `up_of(q)` | Which way a rotated thing faces |
| `angle_of(q)` · `angle_between(a, b)` | Radians |
| `same_rotation(a, b, tol)` | **Use this to compare rotations**, not `nearly_equal` |
| `slerp(a, b, t)` | Constant speed along the shortest arc |
| `nlerp(a, b, t)` | Cheaper, follows the same arc at a varying rate |
| `rotate_toward(current, target, max_radians)` | Turns at most that far, then lands exactly |

```cpp
d1::Quat facing = d1::quat_look_rotation(target - position);
transform.rotation = d1::rotate_toward(transform.rotation, facing, turn_speed * dt);
```

**`q` and `-q` are the same rotation** — the four numbers differ, every vector lands in the same place. `same_rotation` knows that; `nearly_equal` does not.

**`inverse` normalizes first, deliberately.** The textbook quaternion inverse of a quaternion of length L has length 1/L, and feeding that to `rotate` scales the vector by 1/L² — a silent shrinking bug that appears once accumulated multiplications drift off unit length. Since a `Quat` here always means a rotation, `inverse` returns one. For a unit quaternion the two definitions agree exactly.

**Euler angles at the poles.** Pitching to straight up or straight down is gimbal lock: yaw and roll become the same axis and only their sum survives. `quat_to_euler` reports roll as 0 there and folds everything into yaw. The numbers that come back are not the ones that went in, but the rotation is identical.

## `math/mat.h`

`Mat3` and `Mat4`, **column-major**. A default matrix is the identity.

| | |
|---|---|
| `m[c]` | Column `c`, as a `Vec4` (or `Vec3`) |
| `m[c][r]` | Row `r` of column `c` |
| `row(m, r)` | A whole row |
| `data(m)` | The 16 floats of a `Mat4`, or the 9 of a `Mat3`, ready for `glUniformMatrix4fv` / `3fv` with `GL_FALSE` |
| `mat4_identity` · `mat3_identity` | |
| `mat4_from_columns(...)` · `mat4_from_rows(...)` | `from_rows` takes it as written on paper |
| `mat3_from_columns(c0, c1, c2)` · `mat3_from_rows(r0, r1, r2)` | The same, for `Mat3` |
| `a * b` | **`b` applies first** |
| `m * Vec4` | |
| `transform_point(m, Vec3)` | Carried by the translation (w = 1) |
| `transform_direction(m, Vec3)` | **Not** moved by the translation (w = 0) |
| `transform_perspective(m, Vec3)` | Divides by w. For projection matrices |
| `transpose(m)` · `determinant(m)` | |
| `inverse(m)` | Returns the **identity** for a singular matrix, never NaN |
| `mat4_translation(v)` · `mat4_scale(v)` · `mat4_scale(float)` | |
| `mat4_rotation_x/y/z(radians)` · `mat4_from_quat(q)` · `mat3_from_quat(q)` | |
| `mat4_trs(translation, rotation, scale)` | Scale, then rotate, then translate |
| `decompose(m, translation, rotation, scale)` | Back into the three pieces |
| `normal_matrix(model)` | The `Mat3` that transforms surface normals |
| `look_at(eye, target, up)` | A view matrix |
| `perspective(fov_y, aspect, near_plane)` | **Reversed-Z, infinite far plane** — see below |
| `ortho(l, r, b, t, near_plane, far_plane)` | Depth maps near→0, far→1 |
| `ortho_2d(width, height)` | Pixels, origin top-left. What 2D rendering uses |
| `mat3_from_mat4(m)` · `mat4_from_mat3(m)` | |
| `quat_from_mat3(m)` · `quat_from_mat4(m)` | Matrix back to a rotation |
| `nearly_equal(a, b, tol)` | |

```cpp
const d1::Mat4 mvp = projection * view * model;      // right to left
glUniformMatrix4fv(location, 1, GL_FALSE, d1::data(mvp));
```

**`transform_point` versus `transform_direction`.** A position is carried along by the translation; a velocity or a normal is not. Using the wrong one is among the most common bugs in 3D code, and it looks like a direction wandering off with the object's position.

**Reversed-Z, and the three settings it needs.** `perspective` maps the near plane to depth **1**, with distance falling toward 0 and never reaching it — so there is no far plane and nothing is ever too far to draw. Floats are densest near zero, which is now where distant geometry sits, and that is what stops z-fighting at range. Three GL settings must match, and **all three fail silently**:

```cpp
glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);   // GL 4.5+
glDepthFunc(GL_GREATER);                        // not GL_LESS
glClearDepth(0.0);                              // not 1.0
```

Miss the first and the scene is squashed; miss either of the others and it renders inside out. `near_plane` is the only thing still costing precision, so keep it as large as the game can stand.

**Why `near_plane` and not `near`.** `<windows.h>` defines `near` and `far` as macros. Nothing in the engine includes it, but a game might, and the resulting error is unreadable.

## `math/transform.h`

`Transform` — position, rotation and scale as three readable pieces rather than sixteen floats. Gameplay code holds one of these; the renderer asks for the matrix once a frame.

| | |
|---|---|
| `Transform{ .position, .rotation, .scale }` | Defaults: origin, identity, scale 1 |
| `transform_identity` | |
| `to_matrix(t)` · `transform_from_matrix(m)` | |
| `transform_point(t, p)` · `transform_direction(t, d)` | |
| `transform_rotation_only(t, d)` | Ignores position **and** scale. For normals and headings |
| `forward_of(t)` · `right_of(t)` · `up_of(t)` | |
| `parent * child` | Stack a child onto its parent |
| `inverse(t)` | |
| `lerp(a, b, t)` | Position and scale lerp, rotation slerps |
| `look_at(t, target, up)` | Turns `t` to face a point. Modifies in place |
| `nearly_equal(a, b, tol)` | Compares rotation with `same_rotation` |

```cpp
d1::Transform player{ .position = {0, 1, 0} };
d1::look_at(player, enemy.position);
const d1::Mat4 model = d1::to_matrix(player);
```

**The one limitation.** A `Transform` cannot represent shear, and combining a non-uniform scale with a rotation produces shear. Composing or inverting such a transform gives the nearest shear-free answer rather than the exact one. Uniform scale — the overwhelmingly common case — is always exact. Go through `Mat4` if it matters.

## `math/dvec.h`

`DVec2`, `DVec3`, `DMat4` — double precision, for **world positions in large worlds and nothing else**.

A float has about 7 significant digits: fine at 10 km, about a metre of resolution at 10,000 km, at which point objects visibly snap as they move. A double has about 16, which covers a solar system.

Deliberately a **subset** of `vec.h`. Cross products, reflection and interpolation belong on the float side, after rebasing. Wanting one of them here usually means the rebase should happen earlier.

| | |
|---|---|
| `+` `-`, `* double`, `/ double`, `+=`, `-=`, `v[i]` | |
| `dot` · `cross` (DVec3) · `length` · `length_squared` | |
| `distance` · `distance_squared` · `normalize` · `lerp` | |
| `nearly_equal(a, b, tol)` | Tolerance defaults to `epsilon_d` |
| `to_double(Vec2/Vec3)` | Always exact — every float is a double |
| `to_float(DVec2/DVec3)` | Lossy. Only for values that are already small |
| **`to_local(world_position, origin)`** | **The floating-origin operation.** Subtracts in double, returns `Vec3` |
| `to_world(local_position, origin)` | Back the other way |
| `DMat4` · `dmat4_identity` · `dmat4_translation(t)` | Rotation stays float — a turn needs no more precision |
| `dmat4_from_quat(q)` · `dmat4_trs(t, r, s)` | |
| `transform_point(m, DVec3)` · `transform_direction(m, DVec3)` · `a * b` | |
| **`to_local_matrix(m, origin)`** | Rebases and narrows to a float `Mat4` for the GPU |

```cpp
const d1::DVec3 camera_origin = camera.world_position;
const d1::Vec3  relative      = d1::to_local(ship.world_position, camera_origin);
draw(d1::mat4_translation(relative));   // float from here on
```

**Why `to_local` exists rather than "subtract them yourself".** The subtraction has to happen in double, where both numbers still have all their digits, and only the small result narrowed. Narrowing first and subtracting second throws the precision away before the subtraction can use it — and at 150 million km, two points a centimetre apart become the *same float*. `examples/03_math` shows exactly that happening.


## `math/shapes.h`

The eight shapes the engine describes the world with, and the queries that belong to one shape on its own. Plain aggregates, so designated initializers work.

They live in `math/` rather than `physics/` because most of what uses them is not physics: culling needs a `Frustum` and an `AABB`, picking needs a `Ray`, an audio source needs a `Sphere`. If they lived in `physics/`, a 2D game would have to link the solver to ask whether two boxes overlap.

| Shape | Is | Used for |
|---|---|---|
| `Ray` | `origin`, `direction` (**must be normalized**) | Picking, line of sight, bullets |
| `AABB` | `min`, `max` | Broad phase, culling, spatial indexes, BVH nodes |
| `Sphere` | `center`, `radius` | The cheapest test there is; bounding volumes |
| `Plane` | `normal`, `distance` | Frustum sides, ground, water, "which side" |
| `OBB` | `center`, `half_extents`, `rotation` | A box that rotates without growing |
| `Capsule` | `a`, `b`, `radius` | What nearly every character is |
| `Triangle` | `a`, `b`, `c` | What all loaded geometry is made of |
| `Frustum` | `planes[6]`, pointing inward | What the camera can see |

**Ray**

| | |
|---|---|
| `ray_at(ray, distance)` | The point that far along. **In metres**, because direction is unit length |
| `ray_from_points(from, to)` | Normalizes for you |

**AABB**

| | |
|---|---|
| `aabb_from_center_size(c, size)` · `aabb_from_min_max(a, b)` | `from_min_max` sorts the corners |
| `aabb_empty()` | Built **inside out**, so the first `expand` snaps to that point |
| `center` · `size` · `half_size` · `volume` · `surface_area` | `surface_area` is what a BVH splits on |
| `is_valid(box)` | False for an `aabb_empty()` that was never expanded |
| `contains(box, point)` · `contains(box, inner)` | The surface counts as inside |
| `expand(box, point)` · `merge(a, b)` · `grow(box, amount)` | |
| `corners(box)` | All eight, as a `std::array` |
| `transform_aabb(m, box)` | The axis-aligned box around a transformed box |
| `sphere_from_aabb` · `aabb_from_sphere` · `aabb_from_obb` · `aabb_from_capsule` · `aabb_from_triangle` | |

`transform_aabb` **grows**. A rotated box is not axis-aligned, so the result is the smallest AABB still containing it, which is bigger than the original — and transforming repeatedly grows it every time. Keep the untransformed box and re-derive, or use an `OBB`, which rotates without growing.

**Plane** — `signed_distance` is **positive in front**, the side the normal points to. Everything else assumes that sign.

| | |
|---|---|
| `signed_distance(plane, point)` | |
| `plane_from_point_normal(p, n)` · `plane_from_points(a, b, c)` | Counter-clockwise winding from the front |
| `project_onto(plane, point)` · `normalize(plane)` | `normalize` rescales a non-unit normal |
| `plane_everything_inside` · `is_degenerate(plane)` | A plane everything is in front of — see `Frustum` |

**OBB**

| | |
|---|---|
| `obb_from_aabb(box)` · `contains(obb, point)` · `corners(obb)` · `axes_of(obb)` | |
| `to_obb_space(obb, p)` · `from_obb_space(obb, local)` | In its own space it is an AABB at the origin — most OBB tests are an AABB test wearing this conversion |

**Capsule**

| | |
|---|---|
| `capsule_standing(base, total_height, radius)` | From the height a character controller thinks in. `a` and `b` are the ends of the **inner segment**, not of the capsule |

**Triangle**

| | |
|---|---|
| `normal_of` · `area` · `centroid` · `plane_of` | Counter-clockwise winding, as OpenGL and glTF use |
| `barycentric(tri, point)` | The three weights that mix the corners back into that point |

`barycentric` is how a raycast hit becomes a texture coordinate or an interpolated normal: take the same weights and mix those instead. All three between 0 and 1 means inside; they always sum to 1.

**Frustum**

| | |
|---|---|
| `frustum_from_matrix(view_projection)` | Six planes, straight out of the matrix |
| `frustum::left` `right` `bottom` `top` `near_plane` `far_plane` `count` | Indices into `planes` |

Gribb and Hartmann's trick: clip space is just the box `-w <= x,y <= w` and `0 <= z <= w`, and each of those six inequalities is already a plane equation once the matrix rows are added or subtracted. No camera parameters needed, and it works for perspective and orthographic alike.

**The depth planes are worth reading twice.** With the engine's reversed-Z `perspective()`, index `near_plane` holds the near plane and index `far_plane` holds a **degenerate** plane — that is what "the far plane is at infinity" means in practice. It is stored as `plane_everything_inside` so a culling loop can test all six without a special case. A conventional projection such as `ortho()` produces both depth planes properly but with the two **swapped** in the array. That never changes a culling result, since all six are tested either way; it only matters if you go looking at one by name.

## `math/closest_point.h`

Given a point and a shape, the nearest spot on that shape. One question that answers a lot of others: "do these overlap" is usually "is the closest point nearer than the sum of the radii", and "which way do I push this character out of the wall" is the direction to it.

| | |
|---|---|
| `closest_point_on_segment(a, b, point)` | Project onto the line, then **clamp** to the ends |
| `closest_point_on_aabb(box, point)` | One clamp per axis |
| `closest_point_on_obb(obb, point)` | |
| `closest_point_on_sphere(sphere, point)` | On the **surface** — a point inside gets pushed out |
| `closest_point_on_plane(plane, point)` | |
| `closest_point_on_triangle(tri, point)` | Including edges and corners |
| `closest_points_on_segments(a0, a1, b0, b1, out_a, out_b)` | The nearest pair, one on each |
| `closest_point_on_capsule_axis(capsule, point)` | On the inner segment, not the surface |
| `distance_to(shape, point)` · `distance_squared_to(box, point)` | 0 when inside or on it |
| `signed_distance_to(sphere, point)` | **Negative inside** — the magnitude is the push-out distance |

Every function except `closest_point_on_sphere` returns a point already inside unchanged, rather than pushing it to the nearest surface.

**Why the triangle case is forty lines and not four.** A triangle divides the space around it into seven regions — three near a corner, three beside an edge, one in front of the face — and the answer is different in each. Projecting onto the plane and clamping is wrong in the corner regions, subtly, and that is what makes characters snag on the edges of ramps. `examples/03_math` draws all seven.

## `math/intersect.h`

The two questions the engine asks about pairs of shapes. There are **no distance limits** here: a raycast reports the first hit at any distance, and a caller wanting a 10-metre limit checks `hit.distance` itself. That keeps each one a piece of geometry rather than geometry plus policy.

**`raycast(ray, shape)` → `RayHit`**, for `Plane`, `Sphere`, `AABB`, `Triangle`, `OBB` and `Capsule`.

| `RayHit` | |
|---|---|
| `hit` | False on a miss, and everything else is then zero |
| `distance` | **World units**, because the ray direction is unit length |
| `point` | |
| `normal` | **Always faces back toward the ray** |
| `explicit operator bool` | So `if (raycast(...))` reads naturally |

```cpp
const d1::RayHit hit = d1::raycast(d1::ray_from_points(eye, target), enemy_bounds);
if (hit && hit.distance < weapon_range) apply_damage(hit.point, hit.normal);
```

A ray that starts **inside** a shape reports a hit at distance 0 rather than a miss. A triangle is **double-sided**, with the normal flipped when hit from behind.

**`overlaps(a, b)` → `bool`**

| | |
|---|---|
| `AABB` ↔ `AABB` | Six comparisons and no arithmetic — why the broad phase uses these |
| `Sphere` ↔ `Sphere` | Squared, so no square root |
| `AABB` ↔ `Sphere` · `OBB` ↔ `Sphere` · `Triangle` ↔ `Sphere` | Either argument order |
| `Capsule` ↔ `Sphere` · `Capsule` ↔ `Capsule` | |
| `Plane` ↔ `Sphere` · `Plane` ↔ `AABB` | True when it straddles the plane |
| `Frustum` ↔ `Sphere` · `Frustum` ↔ `AABB` | Culling |
| `side_of(plane, shape)` | `+1` in front, `-1` behind, `0` straddling |
| `contains(frustum, point)` | |

**What frustum culling promises, and what it does not.** It can keep something that is actually off screen — a box just past a corner can sit in front of every plane individually while being outside the pyramid they form. That is the standard trade and the right one: the mistake costs one wasted draw, and the exact test costs more than it saves. It never discards something visible, which is the direction that would leave a hole in the picture.

## `math/easing.h`

Reshapes a 0..1 progress value into a 0..1 progress value that moves differently. The highest ratio of "how a game feels" to "lines of code" anywhere in the engine: a menu that slides in at constant speed reads as cheap, and the same menu on an ease-out curve reads as considered.

Three shapes in every family:

| | |
|---|---|
| `ease_in_*` | Slow at the start, fast at the end — something entering |
| `ease_out_*` | Fast at the start, slow at the end — something arriving |
| `ease_in_out_*` | Slow at both ends — something moving between two places |

**Almost everything a player sees wants `ease_out`.** Things should arrive gently.

Eleven families, each in all three shapes. Every one takes `t` in 0..1 and returns the reshaped progress.

| Family | In | Out | In-out | Feels like |
|---|---|---|---|---|
| — | `ease_linear` | | | No easing at all |
| quad | `ease_in_quad` | `ease_out_quad` | `ease_in_out_quad` | The gentlest. A safe default |
| cubic | `ease_in_cubic` | `ease_out_cubic` | `ease_in_out_cubic` | A little more pronounced |
| quart | `ease_in_quart` | `ease_out_quart` | `ease_in_out_quart` | Stronger again |
| quint | `ease_in_quint` | `ease_out_quint` | `ease_in_out_quint` | Strong; nearly all the motion at one end |
| sine | `ease_in_sine` | `ease_out_sine` | `ease_in_out_sine` | Very subtle — often the right amount |
| expo | `ease_in_expo` | `ease_out_expo` | `ease_in_out_expo` | The sharpest of the plain family |
| circ | `ease_in_circ` | `ease_out_circ` | `ease_in_out_circ` | Mechanical; starts or stops abruptly |
| back | `ease_in_back` | `ease_out_back` | `ease_in_out_back` | Winds up, or overshoots and settles |
| elastic | `ease_in_elastic` | `ease_out_elastic` | `ease_in_out_elastic` | A spring, ringing down |
| bounce | `ease_in_bounce` | `ease_out_bounce` | `ease_in_out_bounce` | Four diminishing hops |

Plus `smootherstep(t)`, Perlin's fade curve, which is flatter at the ends than `smoothstep` because its *second* derivative is zero there too.

| | |
|---|---|
| `enum class Easing` | Every curve as a value, so a tween can be stored in a save file or a tool |
| `ease(curve, t)` | Dispatch. **Saturates `t` first**, so a frame timer overshooting 1 cannot make elastic do something wild |
| `name_of(curve)` | For debug UI and tools |

```cpp
const float t = d1::saturate(elapsed / duration);
panel.x = d1::lerp(start_x, end_x, d1::ease(d1::Easing::OutBack, t));
```

Every curve is **exact at both ends** — `f(0)` is 0 and `f(1)` is 1. A tween that stops at 0.9998 never finishes, and that bug is maddening to find because it looks like the animation is merely slow.

**`back` and `elastic` deliberately leave 0..1**, and the direction matters: an *in* curve winds up backwards before setting off (in-elastic reaches about −0.37), an *out* curve overshoots the target and settles back (out-elastic reaches about +1.37). Getting those the wrong way round is the one mistake here that still looks plausible in motion.

## `math/track.h`

A value described at a few points along 0..1 and read back anywhere between them. Header-only, allocation-free, and flat enough to live inside other structs by value.

| | |
|---|---|
| `max_track_stops` | 4 |
| `struct Track<T>` | `stops` `count` — both public |
| `Track::Stop` | `at` (where along 0..1) · `value` · `curve` (the shape *leaving* this stop) |
| `Track::add(at, value, curve = Linear)` | Appends a stop. **Returns false** when the track is full or when `at` is before the previous stop |
| `Track::at(t)` | The value at `t` |
| `Track::empty()` · `clear()` | |
| `constant_track(value)` | One stop |
| `from_to_track(from, to, curve = Linear)` | Two stops, at 0 and 1 |

```cpp
d1::Track<float> alpha;
alpha.add(0.0f, 0.0f, d1::Easing::OutQuad);   // fade in fast...
alpha.add(0.15f, 1.0f, d1::Easing::InCubic);  // ...then away slowly
alpha.add(1.0f, 0.0f);
const float a = alpha.at(age / lifetime);
```

**This exists because a tween cannot flash.** [`Tween`](#animtweenh) moves a value along a curve, and its value is `lerp(from, to, e)` — so a shape that starts and ends in the same place forces `from == to` and is constant however it is eased. Checked rather than assumed: **none of the 33 curves in `easing.h` can express alpha 0 → 1 → 0**, and two of the five effects a 2D game ships with (fire and smoke) want exactly that, while three of the five need three points for their colour.

**It is in `math/` rather than beside `Tween` in `anim/` because it owns no clock.** You hand it a `t` you already have. `tween.h` said as much about itself before this file existed — *"if `render2d/` ever needs one, that is the moment to move it down"* — and since `render2d` and `anim` are siblings under [rule 1](README.md#six-architectural-rules), there was nowhere else it could have gone.

**It was also the cheaper option, which is the opposite of what was expected.** A track describes a *population*, so it belongs to one emitter rather than one particle, and the per-particle cost drops from a from/to pair to the single random draw the track scales. At 100,000 particles over three animated properties: 3515 KB as per-particle pairs against 1172 KB as one shared track.

**The curve on a stop shapes the span *leaving* it**, so a fast rise and a slow fall is two stops with two different curves. The curve on the last stop is never read.

**It cannot be built out of order.** `add()` refuses a stop that sits before the previous one, so `at()` may walk forward and trust what it finds. A shuffled track does not crash, it answers nonsense — the worst kind of wrong — and `math/` includes nothing outside itself, so it has no assert to call. Making it impossible beats asserting it.

**Two stops in the same place are allowed** and are how a hard switch is spelled: the second wins from there on, with no ramp.

**Outside the range the ends are held, never extrapolated.** Both holds are load-bearing rather than shortcuts: dropping them changes 581,044 answers out of 3.6 million, almost all of them tracks whose first or last two stops coincide.

**An empty track answers `T{}`**, which for a colour is transparent black — so callers that mean "no track, leave this alone" check `empty()` first. `particle_sprite()` does exactly that.

**There is no guard against dividing by a zero-width span, deliberately.** Reaching segment *i* requires `t` to be both past `stops[i].at` and at or before `stops[i+1].at`, and when those are equal no `t` is both — measured at zero hits over 3.6 million lookups across 300,000 randomly built tracks. A mutation that removed the guard is why the guard is gone rather than why a test was added for it.

## `math/curve.h`

Smooth paths through space. Templates on the point type, so the same call works for `float`, `Vec2` and `Vec3`.

**Bezier or Catmull-Rom?** A Bezier is steered by control points it does not pass through — which is exactly how every vector drawing tool works, and what you want when a curve is being shaped by hand. A Catmull-Rom passes through every point it is given, which is what you want for a camera rail, a patrol route or a road through waypoints. Nobody wants to invent control handles for points they already placed.

| | |
|---|---|
| `bezier_quadratic(p0, p1, p2, t)` · `bezier_cubic(p0, p1, p2, p3, t)` | Starts at the first point, ends at the last |
| `bezier_quadratic_tangent(...)` · `bezier_cubic_tangent(...)` | Direction of travel, **not normalized** |
| `catmull_rom(p0, p1, p2, p3, t)` | Passes through `p1` at t=0 and `p2` at t=1 |
| `catmull_rom_tangent(...)` | |
| `spline_at(points, t)` · `spline_tangent_at(points, t)` | Across a whole `std::span` of points, t from 0 to 1 |
| `spline_point(points, segment, t)` · `spline_tangent(points, segment, t)` | One segment at a time |
| `spline_segment_count(point_count)` | |
| `bezier_cubic_length(...)` · `spline_length(points, samples)` | By sampling |

```cpp
const std::vector<d1::Vec3> rail = load_waypoints();
camera.position = d1::spline_at(std::span<const d1::Vec3>{rail}, progress);
camera.rotation = d1::quat_look_rotation(d1::spline_tangent_at(std::span<const d1::Vec3>{rail}, progress));
```

**The parameter is not distance, and this catches everyone once.** Stepping `t` evenly does not move along the curve evenly: where control points are far apart the curve covers more ground per unit of `t`. On the five-waypoint path in `examples/03_math`, the longest tenth of `t` covers 3.2 times as much ground as the shortest — which on a camera rail reads as the camera lurching between waypoints. `spline_length` and `bezier_cubic_length` are the measuring half of the fix; a full reparameterization table belongs with the systems that need it, and will be built in `anim/` rather than guessed at here.

The first and last segments of a spline have no outside neighbour to take their heading from, so the end point is reused — an open path leaves its first point heading straight at its neighbour, rather than behaving like a closed loop.

## `math/noise.h`

Numbers that look random but vary *smoothly*, so nearby points give nearby values and the result reads as terrain or cloud rather than as static. `Random` gives independent values, and a heightmap built from those is a field of spikes with nothing connecting them.

**Everything is seeded and deterministic**: the same coordinates and seed give the same value on every machine and every run. A world grown from a seed has to come back identical, and a bug in generated terrain has to be reproducible.

| Function | Returns | Is |
|---|---|---|
| `value_noise_2d(p, seed)` · `value_noise_3d` | −1..1 | Lattice values, smoothly blended. Cheapest, and the grid stays faintly visible |
| `perlin_2d(p, seed)` · `perlin_3d` | −1..1 | A *direction* per lattice point rather than a value. The default choice |
| `simplex_2d(p, seed)` · `simplex_3d` | −1..1 | Perlin's own replacement: fewer corners, no directional bias, scales better |
| `worley_2d(p, seed)` · `worley_3d` | 0..~1.2 | Distance to the nearest scattered point. Cells, cracked earth, scales, stone |
| `worley_f1f2_2d(p, seed)` | two distances | Nearest and second-nearest; their difference draws the cell borders |

Perlin is **exactly zero at every lattice point** — that is what removes the blockiness value noise has, and it is a sharp check that the gradients are right.

**Fractals.** One octave is a smooth blur; six octaves at halving amplitude is a mountain range. The first gives the mountains, the next the ridges, the next the boulders, the next the gravel.

| | |
|---|---|
| `struct FractalSettings` | `octaves` (4), `lacunarity` (2.0), `gain` (0.5), `seed` |
| `fbm_2d(p, settings)` · `fbm_3d` | −1..1. The standard stack, and the default for terrain height |
| `turbulence_2d(p, settings)` | 0..1. The noise folded at zero — clouds, smoke, fire |
| `ridged_2d(p, settings)` | 0..1. The same fold inverted — mountain ridges and eroded canyons |

```cpp
const float height = d1::fbm_2d({world_x * 0.01f, world_z * 0.01f},
                                { .octaves = 6, .seed = world_seed }) * 200.0f;
```

**One surprise worth knowing before it costs an afternoon: adding octaves makes the result *quieter*, not louder.** The sum is divided by the total amplitude to keep it in range, so extra octaves move energy out of the base layer into the fine ones rather than piling it on top. Going from one octave to six drops the spread of the values by about 40%, so terrain gets more detailed and flatter at the same time and the height scale usually wants raising to compensate.

`fbm` also rarely passes about ±0.7 in practice even though it is bounded by ±1 — reaching the extreme would need every octave to peak in the same place. Remap rather than assuming the full range if a heightmap has to span exactly 0..1.


---

# platform

The boundary with the operating system. Nothing above this layer includes an OS header.

## `platform/window.h`

| | |
|---|---|
| `struct WindowDesc` | `title`, `width`, `height`, `vsync`, `gl_debug` |
| `Window(desc)` | Opens a window with an OpenGL 4.6 core context and loads GL functions |
| `Window::ok()` | **Check this first.** False if creation failed; the reason is logged |
| `Window::should_close()` | True after a close request or Esc |
| `Window::poll_events()` | Pump the event queue. Call once per frame |
| `Window::swap()` | Present the finished frame |
| `Window::width()` / `height()` | Size in **pixels**, not screen units |
| `Window::poll_events(input)` | The same, and translates every key, mouse and gamepad event into that `Input` |
| `Window::request_close()` | Ask the loop to stop, from anywhere |
| `Window::set_mouse_captured(b)` · `mouse_captured()` | Hide and lock the cursor, so the mouse reports movement rather than position |
| `Window::set_text_input(b)` · `text_input()` | Whether typed characters arrive in `Input::text()`. Off by default |
| `Window::set_event_hook(hook, user)` | Lets one more listener see every raw event before Window makes sense of it. **platform/ only**: the event arrives as a `const void*` that is really an `SDL_Event`, because a typed parameter would put SDL in this header. A hook cannot swallow an event — see [`platform/debug_ui.h`](#platformdebug_uih) |
| `Window::EventHook` | `void (*)(void* user, const void* sdl_event)` |

```cpp
d1::Window window({ .title = "my game", .width = 1280, .height = 720 });
if (!window.ok()) return 1;

while (!window.should_close()) {
    window.poll_events();
    // draw
    window.swap();
}
```

Neither SDL nor OpenGL appears in this header, so including it costs you nothing. One window per program for now.

`WindowDesc::close_on_escape` is on by default, which is a convenience for examples and tools and the wrong default for a game — Esc normally opens a menu. A game turns it off and decides for itself from `Input`.

There is one SDL event queue, so there is one place that reads it: this. `poll_events(input)` is the overload that feeds everything else.

## `platform/input.h`

What the keyboard, mouse and gamepads are doing — and what they were doing last frame, which is what makes *down* and *just pressed* two different questions.

| | |
|---|---|
| `Input::begin_frame()` | **Once per frame, before events are pumped.** Moves this frame to last frame and clears the per-frame values |
| `Input::down(key)` · `pressed(key)` · `released(key)` | State, and the two edges |
| `Input::any_key_pressed()` | For "press any key" |
| `Input::down(button)` · `pressed` · `released` | The same for `MouseButton` |
| `Input::mouse_position()` · `mouse_delta()` · `wheel()` | Pixels from the top-left; pixels moved this frame; notches this frame |
| `Input::gamepad_connected(pad)` · `gamepad_count()` · `gamepad_name(pad)` | |
| `Input::down(button, pad)` · `pressed` · `released` | The same three questions for `GamepadButton` |
| `Input::axis(axis, pad)` | Raw, −1..1 for sticks and 0..1 for triggers, no deadzone |
| `Input::left_stick(pad, deadzone)` · `right_stick(...)` | Deadzoned, **with Y already flipped so up is +1** |
| `Input::rumble(low, high, seconds, pad)` | Both motors, 0..1. Silent on a pad without them |
| `Input::text()` | What was typed this frame, UTF-8. Needs `Window::set_text_input(true)` |
| `apply_deadzone(stick, deadzone)` | The radial deadzone, on its own |
| `Input::set_key` · `set_mouse_button` · `set_mouse_position` · `add_mouse_delta` · `add_wheel` · `add_text` | Fed in by the event pump |
| `Input::set_gamepad_button` · `set_gamepad_axis` · `open_gamepad` · `close_gamepad` · `gamepad_slot` | The same, for pads and hotplug |
| `enum class Key` · `MouseButton` · `GamepadButton` · `GamepadAxis` | |
| `max_gamepads` | 4 |

```cpp
d1::Input input;
while (!window.should_close()) {
    input.begin_frame();        // first, always
    window.poll_events(input);

    if (input.pressed(d1::Key::Space)) jump();
    move(input.left_stick());
}
```

**Miss `begin_frame()` and `pressed()` stays true for as long as the key is held.** That is the one way to use this wrongly.

`Key` values are *physical positions*, not letters: `Key::W` is the key where W sits on a US layout and stays that key on a French one, which is what a movement binding wants. Gamepad buttons are named for the Xbox layout because that is what the API is named after; SDL maps them by position, so a binding to `A` is the bottom face button on a PlayStation pad too.

**The deadzone is radial, not per-axis.** A square deadzone lets a stick pushed diagonally register while the same stick pushed straight up does not, which feels like a broken pad. It also rescales what is left, so crossing the edge starts from nothing instead of jumping.

Nothing in this class talks to SDL — `Window` translates events into its `set_*` and `add_*` methods, and those are public for exactly that reason. A game never calls them; `Window::poll_events(input)` does. They are also how the tests drive this class with no window and no driver, which is why its edge detection and deadzones are tested at all.

## `platform/action_map.h`

Names in front of the hardware, so the game asks about `"jump"` rather than about a key.

| | |
|---|---|
| `bind(action, key / mouse button / gamepad button)` | Bindings **accumulate**: several ways to do one thing |
| `bind_axis(name, negative_key, positive_key)` | Two keys as one axis, reading −1, 0 or +1 |
| `bind_axis(name, gamepad_axis, scale, deadzone)` | One axis on its own — right for a trigger |
| `bind_stick(name, gamepad_axis, scale, deadzone)` | One component of a stick, deadzoned as a pair — right for a stick |
| `down(input, action)` · `pressed` · `released` | True if **any** binding is |
| `axis(input, name, pad)` | The binding pushed furthest wins |
| `axis2(input, x, y, pad)` | Two axis names as one `Vec2` |
| `clear(action)` · `clear_all()` | |
| `bindings(action)` · `axis_bindings(name)` | What is bound, or null |
| `struct ActionBinding` | One way to trigger an action: a `Kind` and the key or button code |
| `struct AxisBinding` | One way to drive an axis: a `Kind`, the keys or axis, a `scale` and a `deadzone` |

```cpp
d1::ActionMap actions;
actions.bind("jump", d1::Key::Space);
actions.bind("jump", d1::GamepadButton::A);          // both, at once
actions.bind_axis("forward", d1::Key::S, d1::Key::W);
actions.bind_stick("forward", d1::GamepadAxis::LeftY);

if (actions.pressed(input, "jump")) player.jump();
player.move(actions.axis2(input, "right", "forward"));
```

An unbound name is silent rather than an error — a game may ship with an action nobody has bound.

**An axis takes the binding pushed furthest, not the sum.** Summing would let a resting stick's drift cancel a key that is fully held, and would let two devices add past 1. Taking the largest lets a player switch from keyboard to pad mid-game without anything being told.

## `platform/debug_ui.h`

Dear ImGui, set up on our window and context, and otherwise out of the way.

| | |
|---|---|
| `DebugUI::create(window, settings_file = nullptr)` | Context + SDL3/OpenGL3 backends, and an event hook on the window. **Null settings file writes nothing** |
| `DebugUI::destroy()` | Also run by the destructor |
| `DebugUI::begin()` · `end()` | Once each per frame. `end()` last, so the UI lands on top of the world |
| `DebugUI::wants_mouse()` · `wants_keyboard()` | **Check before letting a click or keypress reach the game.** Both false while the mouse is captured, and while hidden |
| `DebugUI::visible()` · `set_visible(v)` · `toggle_visible()` | The one switch every debug panel is drawn behind. Defaults to visible |
| `DebugUI::ok()` | |
| `fps_overlay(fps, frame_ms, corner = Corner::TopRight)` | A few pixels in a corner. Click-through, and **not** behind `visible()` |
| `Corner::TopLeft` · `TopRight` · `BottomLeft` · `BottomRight` | |

```cpp
d1::DebugUI ui;
ui.create(window);

while (running) {
    window.poll_events(input);
    ui.begin();

    ImGui::Begin("stats");
    ImGui::Text("%.0f fps", timer.fps());
    ImGui::End();

    draw_the_world();
    ui.end();            // the UI goes on top, so this is last
    window.swap();
}
```

**It is this thin on purpose.** ImGui is already the interface; wrapping it would add things to maintain and put a layer between you and the documentation everyone else is reading. What needed writing is only the part ImGui cannot know: which window it lives in, where its settings go, and how its backend sees events that `Window` owns.

**Ask before acting on a click.** While the cursor is over an ImGui window `wants_mouse()` is true, and the game should not also fire a weapon or pick an object with that click. Same for `wants_keyboard()` while a debug console has focus. Skipping this is why debug UIs get a reputation for firing the player's gun when you drag a slider.

**One switch hides everything.** Draw every debug panel behind `visible()` and bind a key to `toggle_visible()`:

```cpp
if (actions.pressed(input, "toggle_debug_ui")) ui.toggle_visible();

if (ui.visible()) {
    ImGui::Begin("d1 debug");
    ...
    ImGui::End();
}
d1::fps_overlay(timer.fps(), dt * 1000.0);   // outside, so F1 does not hide it
```

**The engine does not own the key.** F1 is what the examples bind, but a game that wants `~` or F12 should not have to fight us for it — the same reasoning that keeps a keyboard out of the [camera controllers](#gfxcamera_controllerh). `visible()` and its setters work before `create()` and after `destroy()`, so a program can decide how it starts before it has a window.

**Hidden means `wants_mouse()` and `wants_keyboard()` are false too.** A panel nobody can see must not be the reason a click failed to reach the game; that bug looks like the mouse being broken, which is the last place anyone looks. This is the one behaviour here with no test behind it — with no window `created_` is already false, so an assertion cannot tell the visibility check from its absence. `examples/08_debug` logs where each click went instead.

**`fps_overlay()` stays up when everything else is hidden**, so that "the debug UI is off" and "the program has frozen" never look the same. It is `NoInputs`, so clicks pass straight through to the world underneath and it never makes `wants_mouse()` true.

**`settings_file` defaults to null, which writes nothing.** ImGui's own default drops an `imgui.ini` into whatever directory the program was launched from, so running from two places leaves two files in two unrelated ones. Pass a real path when you want layouts to persist.

It lives in `platform/` because ImGui's SDL3 backend needs the `SDL_Window` and every `SDL_Event`, and platform/ is the only layer allowed to know SDL exists. `Window::set_event_hook` is what feeds it; only platform/ code should install one, since only platform/ can know what the `const void*` really is.

**Developer tools only.** Stats, tweakables, plots and inspectors are ImGui. Anything a player sees is ours, in `d1/ui/`.

| | |
|---|---|
| `ConsoleWindow::draw(console)` | The console as its own ImGui window. Up/down recall, tab completes |
| `ConsoleWindow::draw_contents(console)` | The same widgets with no window around them — for a tab or a panel of your own |
| `ConsoleWindow::open` · `input` · `scroll_to_bottom` | |
| `ProfilerWindow::draw(profiler)` | Frame plot and a sorted table of scopes, as its own window |
| `ProfilerWindow::draw_contents(profiler)` | The same, with no window around it |
| `ProfilerWindow::open` · `sort_by_self` · `show_tree` | |

**Two ways in, one body.** `draw()` is `Begin` + `draw_contents()` + `End` and nothing else, so the windowed and embedded forms cannot drift apart. `draw_contents()` is what lets several of these share one window:

```cpp
ImGui::Begin("d1 debug");
if (ImGui::BeginTabBar("##tabs")) {
    if (ImGui::BeginTabItem("Console"))  { console_window.draw_contents(console);   ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem("Profiler")) { profiler_window.draw_contents(profiler); ImGui::EndTabItem(); }
    ImGui::EndTabBar();
}
ImGui::End();
```

`open` is only consulted by `draw()`. Inside a tab the tab bar decides what is shown, so `draw_contents()` ignores it.

Both windows keep their own state rather than putting it in [`core/Console`](#coreconsoleh) and [`core/Profiler`](#coreprofilerh), which know nothing about being looked at. That is what lets those two be tested with no window.

`ProfilerWindow` indents by nesting **only when not sorted by cost** — once reordered the nesting is no longer a tree, and the indent would be a lie.

## `platform/terminal.h`

Type at the terminal the program was launched from, while it keeps running.

| | |
|---|---|
| `TerminalInput::create()` · `destroy()` | **False on Windows**, which is not implemented yet |
| `TerminalInput::poll_line(line)` | True if a whole line was entered. **Never blocks.** Call in a `while` |
| `TerminalInput::ok()` | False once standard input has ended |

```cpp
d1::TerminalInput terminal;
terminal.create();
console.set_echo_to_log(true);      // so the answers come back out

while (running) {
    std::string typed;
    while (terminal.poll_line(typed)) console.run(typed);
    ...
}
```

**Why it exists.** The debug console is a window inside the game, so reading it or typing into it means sitting in front of that window with a mouse. This is the same console over the terminal instead: useful over ssh, useful when the machine is across the room, and useful when somebody driving the build can see the terminal but not the screen. It is also what lets an example be scripted — pipe a list of commands in and read the log back.

**`while`, not `if`.** One `read()` can deliver several lines at once, and each call hands back one. An `if` silently drops everything pasted after the first line.

**The terminal is left in its normal mode** — no raw mode, no `termios`, nothing to restore. A crash therefore cannot leave the user in a shell that has stopped echoing what they type, which is the usual way this feature goes wrong. The cost is that input arrives a line at a time with the terminal's own editing, and there is no tab completion. `ConsoleWindow` has completion; this does not.

**Not `isatty()`.** A pipe or a here-document is a perfectly good source of commands, and is how a scripted run drives an example, so anything open is accepted. When input ends — ctrl-D, or a pipe running dry — `ok()` goes false and `poll_line()` stops answering. That is the end of input, not an error.

It lives in `platform/` because reading a descriptor without blocking is an OS call (`<poll.h>` here, something else on Windows), and [rule 6](README.md#six-architectural-rules) keeps OS headers out of everywhere else. That is what lets `core/Console` stay plain data.

**Windows is an honest gap.** `create()` logs a warning and returns false there, and `poll_line()` then always returns false, so a program using this still builds and runs with the feature simply absent. Writing the Win32 path now would mean shipping code nobody can run until the first Windows build at the end of the project.

## `platform/file_watch.h`

Answers one question: has this file changed since I last asked?

| | |
|---|---|
| `FileWatch(path, poll_interval = 0.25)` | Records the file's current timestamp. A file that does not exist yet is fine |
| `FileWatch::changed()` | True **exactly once** per change. Cheap to call every frame |
| `FileWatch::path()` · `watching()` | What it is watching, and whether it is watching anything |

```cpp
d1::FileWatch watch(d1::asset_path("levels/one.json"));
if (watch.changed()) reload_level();
```

Timestamp polling, not `inotify`, so it behaves identically on Linux and Windows. It only touches the disk when `poll_interval` seconds have passed. A file that vanishes is not reported as a change — an editor saving atomically removes the target for a moment, and reloading a file that is not there helps nobody. A change it cannot see: a rewrite that leaves the timestamp untouched.

`gfx::Shader` already owns two of these, so shaders loaded from files hot reload without you wiring anything up, and [`assets/registry.h`](#assetsregistryh) owns one per file an asset was built from.

---

## `platform/audio_device.h`

Opens the machine's sound output and is the thing a game actually calls to make a noise. SDL and the audio thread appear here and nowhere else above it.

| | |
|---|---|
| `struct AudioDeviceDesc` | `sample_rate` (0 asks the device) · `max_voices` (64) · `command_capacity` (1024) · `block_frames` (512) |
| `AudioDevice(desc = {})` · `ok()` | Every call below is harmless when `ok()` is false |
| `sample_rate()` · `driver_name()` · `device_name()` | |
| `device_channels()` · `device_sample_rate()` | What the *hardware* wants, which SDL converts to |
| `load_wav(path)` | Loads **and converts to this device's rate** |
| `convert(sound)` | The conversion alone, for a generated sound |
| `play(sound, desc = {})` | A `VoiceId`, valid immediately. 0 if the queue is full |
| `stop(id)` · `stop_now(id)` | |
| `set_volume` `set_pitch` `set_pan` `set_position` `set_velocity` `set_looping` `set_paused` | |
| `set_bus_volume` `set_listener` `set_pan_law` `set_doppler_factor` | |
| `play_music(stream, fade = 1.5f)` · `stop_music(fade = 1.5f)` | |
| `stop_sound(sound)` · `stop_all()` | **These wait for the audio thread** |
| `update()` | Once a frame; pumps whatever music is playing |
| `is_playing(id)` · `active_voices()` · `peak()` · `take_clipped_samples()` | |
| `dropped_commands()` · `underruns()` | Both should stay at zero |
| `read_monitor(out, frames)` · `monitor_capacity_frames()` | A copy of what was played, for drawing |
| `pause()` · `resume()` · `paused()` | |

```cpp
d1::Window      window({ .title = "game" });
d1::AudioDevice audio;                       // after the window; see below
if (!audio.ok()) d1::log_warn("no sound, carrying on");

auto blip = audio.load_wav(d1::asset_path("audio/blip.wav"));
const auto engine = audio.play(*loop, { .loop = true, .positional = true });

while (running) {
    audio.set_listener({ .position = camera.position() });
    audio.set_position(engine, ship.position);
    audio.update();
}
```

**The game thread never touches the mixer.** It writes a small record into a lock-free queue and the callback drains it at the top of every block. Taking a lock on the game thread would be *safe* — it is the audio thread that must not wait — but it is not free, and the cost is all in the tail: 839 µs at worst against 14.6 µs for a queue push. See [`core/spsc_ring.h`](#corespsc_ringh) for the measurements.

**The lock is used in exactly two places, on purpose.** `stop_sound()` and `stop_all()` have to be *finished* when they return, because what happens next is a game freeing the samples the audio thread was reading. A queue would have needed a protocol to wait on anyway, and 839 µs during a level teardown is the right trade.

**`is_playing()` is true for a voice the audio thread has not started yet.** `play()` hands back an id immediately and the mixer sees the request a block later, so a mirror lookup alone answers "no" for a sound that is about to play — and a game that restarts anything not playing then starts it twice. That is not hypothetical: it is what `18_audio` did, and the screenshot showed six voices for three sources.

**`load_wav()` converts to the device's rate, and that is worth doing rather than skipping.** A voice whose source rate differs from the device's is read at a fractional step and interpolated at 2.09 ns a sample with an alias floor rising to -26 dB by 8 kHz; converted once at load, the step is exactly 1.0, the read is a straight copy at 1.34 ns, and nothing is interpolated unless a game asks for a pitch change. SDL's resampler does the conversion, which is better than the mixer could afford per sample.

**An `AudioDevice` must be destroyed before the `Window` it shares a program with**, because `Window`'s destructor calls `SDL_Quit()`, which shuts down every subsystem. Declaring it after the window is enough — locals are destroyed in reverse.

**`update()` must be called once a frame** or music goes silent after half a second. It pumps at most three streams: the two the mixer can hold during a crossfade, and one just asked for whose command has not been drained yet.

**`read_monitor()` hands back what actually went to the speakers**, newest first and older frames dropped rather than queued, so a game that reads once a frame sees the most recent sound rather than falling behind. `18_audio` draws it as an oscilloscope. The audio thread never waits for the reader: whatever does not fit is dropped, because making room would mean moving a counter that belongs to the other thread.

**The command struct is one flat record rather than a union.** At 1,024 of them it costs about 150 KB, which this machine will not notice, and the one thing code on this boundary has to be is obvious.

---

# gfx

GPU wrappers, shared by 2D and 3D.

## `gfx/gl_debug.h`

| | |
|---|---|
| `print_gl_info()` | Prints GL vendor, renderer, version and GLSL version |
| `enable_debug_output()` | Installs a `KHR_debug` callback so the driver reports its own errors in plain English |

```cpp
d1::gfx::print_gl_info();
d1::gfx::enable_debug_output();   // once, right after the Window exists
```

Needs a debug context — `WindowDesc::gl_debug`, which is on by default. Safe to call on a driver without `KHR_debug`; it says so and returns. Errors are reported synchronously, so the stack points at the call that caused them.

## `gfx/shader.h`

Two text files in, one GPU program out.

| | |
|---|---|
| `Shader::from_files(vertex, fragment)` | The normal way. Failure is logged, not thrown |
| `Shader::from_source(vs, fs, label)` | For shaders the engine generates. Cannot hot reload — there is no file |
| `Shader::ok()` | **Check this first.** False if it did not compile or link |
| `Shader::bind()` | Make it the current program |
| `Shader::set(name, value)` | `int` `float` `Vec2` `Vec3` `Vec4` `Mat3` `Mat4`. Does **not** require the shader to be bound |
| `Shader::reload()` | Re-read the files and rebuild. False leaves the working program untouched |
| `Shader::reload_if_changed()` | The one to call every frame. Costs a timestamp check four times a second |
| `Shader::location(name)` · `id()` | The cached uniform location, or -1; and the raw GL program name |
| `annotate_shader_log(log, label, source)` | Turns a driver log into `file:line: message`. Exposed so it can be tested |

```cpp
auto shader = d1::gfx::Shader::from_files(d1::asset_path("shaders/flat.vert"),
                                          d1::asset_path("shaders/flat.frag"));
if (!shader.ok()) return 1;

shader.reload_if_changed();          // once a frame; edit the file and watch it change
shader.set("u_mvp", projection * view * model);
shader.bind();
glDrawArrays(GL_TRIANGLES, 0, 3);
```

Move-only: it owns a GPU program, and two objects believing they own one would delete it twice.

Uniform locations are read once when the program links, so setting one by name is a lookup in a small map rather than a round trip to the driver. **A name the shader does not use is not an error** — the GLSL compiler removes uniforms nothing reads, so setting one is ignored and warned about once. `set("u", 0.5)` does not compile and `set("u", 0.5f)` does; there is no `double` overload, on purpose.

A failed reload keeps the last program that worked, so saving a broken shader prints errors and leaves the window running. Compile errors are reported against the file and line they came from, in the shape a compiler uses, with the source line quoted back.

## `gfx/buffer.h`

A block of bytes in GPU memory.

| | |
|---|---|
| `Buffer(type, data, bytes, usage)` | Creates and fills in one step. `data` may be null to allocate without filling |
| `make_buffer(type, span, usage)` | The form most call sites want — hand it a vector or array and the byte count follows |
| `Buffer::update(data, bytes, offset)` | Overwrites part of it. Never grows it; an update that would not fit is refused and logged |
| `Buffer::update_discard(data, bytes)` | Replaces the contents from the start, **orphaning the old allocation first**. What a per-frame buffer wants |
| `Buffer::resize(bytes, usage)` | Throws the contents away and allocates a new size |
| `Buffer::size()` · `type()` · `id()` · `ok()` | |
| `enum class BufferType` | `Vertex` `Index` `Uniform` `Storage` |
| `enum class BufferUsage` | `Static` (uploaded once) · `Dynamic` (every few frames) · `Stream` (every frame) |

```cpp
const std::vector<Vertex> vertices = build_mesh();
d1::gfx::Buffer vbo = d1::gfx::make_buffer(d1::gfx::BufferType::Vertex,
                                           std::span<const Vertex>(vertices));

// A buffer rewritten every frame: allocate once at full size, then update.
d1::gfx::Buffer stream(d1::gfx::BufferType::Vertex, nullptr, bytes,
                       d1::gfx::BufferUsage::Stream);
stream.update_discard(data.data(), data.size() * sizeof(Vertex));
```

**`update_discard()` rather than `update()` for anything rewritten every frame.** A buffer the GPU may still be reading cannot be written until it has finished, so a plain `update()` can end up waiting on last frame's draw. Orphaning it first — handing the allocation back and asking for another — lets the driver hand over fresh memory at once and free the old one when the draw using it retires. Measured on this machine with 1.53 MB of sprite vertices a frame: `update()` **1.08 ms**, `update_discard()` **0.70 ms**. The size does not change, so a `VertexArray` already told about the buffer stays correct.

A third option was measured and **not** taken: a persistently mapped ring of three sections, with a fence per section, ran it in **0.50 ms**. That is another 1.4x for about sixty lines and a synchronisation protocol whose failure mode is sprites flickering between two frames' positions. The numbers are recorded here so the case for building it has to beat them.

Move-only: it owns a GPU allocation. Nothing here binds anything — every call names the buffer it acts on, so no function can be broken by whatever ran before it. `BufferUsage` is a hint; getting it wrong costs performance and never correctness.

## `gfx/vertex_array.h`

How to read a buffer: where each attribute of a vertex sits, and how far apart vertices are.

| | |
|---|---|
| `VertexLayout::add(location, type)` | Appends at the next free offset and grows the stride. Chainable |
| `VertexLayout::attributes` · `stride` | What it worked out |
| `struct VertexAttribute` | One entry of that list: `location`, `type`, and the `offset` it was given |
| `enum class AttribType` | `Float` `Vec2` `Vec3` `Vec4` `Int` `IVec2` `IVec3` `IVec4` `UByte4Norm` |
| `attribute_size(type)` | Bytes one attribute occupies |
| `VertexArray::create()` | Makes the GL object. Declare one first and create it once a context exists |
| `VertexArray::set_vertex_buffer(buffer, layout, binding)` | Attaches data and its description |
| `VertexArray::set_index_buffer(buffer, type)` | After this, draw with `glDrawElements` |
| `VertexArray::bind()` · `has_indices()` · `index_type()` · `id()` | |
| `enum class IndexType` | `U16` (up to 65,535 vertices, half the memory) · `U32` |
| `index_size(type)` | 2 or 4 |

```cpp
struct Vertex { d1::Vec3 position; std::uint8_t colour[4]; };
static_assert(sizeof(Vertex) == 16);     // the layout below assumes no padding

d1::gfx::VertexLayout layout;
layout.add(0, d1::gfx::AttribType::Vec3)         // matches layout(location = 0) in vec3
      .add(1, d1::gfx::AttribType::UByte4Norm);  // matches layout(location = 1) in vec4

auto mesh = d1::gfx::VertexArray::create();
mesh.set_vertex_buffer(vbo, layout);
mesh.set_index_buffer(ibo, d1::gfx::IndexType::U16);
mesh.bind();
glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, nullptr);
```

**`location` is a contract with the shader** — it is what `layout(location = N)` says in the vertex shader, and nothing checks that the two agree, so they are read together or not at all.

`UByte4Norm` is four bytes that arrive in the shader as a `vec4` of 0..1. A colour costs 4 bytes instead of 16 and looks identical.

**A VertexArray does not own its buffers.** It refers to them, so they must outlive it. `Mesh` owns both together and is what most code should use once it exists.

## `gfx/mesh.h`

Geometry that owns its buffers and knows how to draw itself.

| | |
|---|---|
| `make_mesh(vertices, layout, indices, primitive)` | The common form — a span of any vertex struct plus 16-bit indices |
| `make_mesh(vertices, layout, primitive)` | The same without indices |
| `Mesh::create(desc)` | The full form, for 32-bit indices, dynamic buffers or allocating without filling |
| `Mesh::draw()` | Binds and issues `glDrawElements` or `glDrawArrays`, whichever it was built for |
| `Mesh::update_vertices(data, bytes, count)` | For a mesh built `Dynamic` or `Stream` — `count` is how many vertices are now live |
| `Mesh::vertex_count()` · `index_count()` · `indexed()` · `primitive()` · `ok()` | |
| `struct MeshDesc` | `vertices` `vertex_bytes` `vertex_count` `layout` `indices` `index_count` `index_type` `primitive` `usage` |
| `enum class Primitive` | `Triangles` `TriangleStrip` `Lines` `LineStrip` `Points` |

```cpp
d1::gfx::VertexLayout layout;
layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);

d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(vertices), layout,
                                        std::span<const std::uint16_t>(indices));
cube.draw();
```

A Mesh **owns** its buffers, unlike `VertexArray`, which only points at them. That is the trade: a VertexArray can share one buffer between several descriptions and a Mesh cannot, in exchange for there being nothing to keep alive by hand.

## `gfx/material.h`

A shader together with everything it needs to run.

| | |
|---|---|
| `Material(shader)` | |
| `Material::set(name, value)` | `int` `float` `Vec2` `Vec3` `Vec4` `Mat3` `Mat4`. Setting a name again **replaces** it |
| `Material::set_texture(name, texture)` | Units are handed out in order; replacing under the same name keeps the unit |
| `Material::apply()` | Applies the state, sets every value, binds every texture, binds the shader |
| `Material::state` | A public `RenderState` — how it is drawn, rather than what with |
| `Material::shader()` · `set_shader(s)` | |
| `Material::values()` · `textures()` | What it is holding |
| `struct MaterialValue` | `name`, a `Kind`, an `int` and a `float[16]` |
| `struct MaterialTexture` | `name`, a `Texture2D*` and the `unit` it binds to |

```cpp
d1::gfx::Material material(&shader);
material.set("u_tint", d1::Vec3{ 1.0f, 0.9f, 0.8f });
material.set_texture("u_albedo", &texture);
material.state.blend = d1::gfx::BlendMode::Alpha;

material.set("u_mvp", projection * view * model);
material.apply();
mesh.draw();
```

**It points at its shader and textures rather than owning them.** Many materials share one shader — and hot-reloading that shader has to reach all of them at once — while one atlas serves a whole scene. So both must outlive the material.

`apply()` sets *everything* every time. A shader's uniforms are global to the program, so a value set for one object stays set for the next one that forgets it; applying the whole material means an object's appearance comes from its own material rather than from whatever was drawn before it. Same argument as `RenderState`, same reason.

Values of different types share one list by recording what each one is and keeping its numbers in a block big enough for a `Mat4`. That wastes a few dozen bytes per value and can be read at a glance — the alternatives were `std::variant` with `std::visit`, which is the template machinery [the code style](README.md#code-style) bans, and one container per type.

## `gfx/camera_controller.h`

The usual ways of moving a camera. A `Camera` knows where it is; these are the opinions about how it got there.

| | |
|---|---|
| `struct CameraInput` | `move` `lift` `look_pixels` `look_rate` `zoom_rate` `zoom_steps` `sprint` — what a controller is told each frame |
| `struct LookAngles` | `yaw` `pitch` `mouse_sensitivity` `stick_speed` `pitch_min` `pitch_max` |
| `LookAngles::turn(input, dt)` | Applies the frame's turning and clamps the pitch |
| `LookAngles::orientation()` | Yaw about world up, then pitch about the camera's own right |
| `LookAngles::forward()` · `right()` | `right` is **always level**, at any pitch |
| `LookAngles::ground_forward()` | Forward flattened onto the ground — what walking uses |
| `FlyController` | `position` `look` `speed` `sprint_multiplier` · `update(camera, input, dt)` |
| `FirstPersonController` | `position` (**the feet**) `eye_height` `look` `speed` `sprint_multiplier` · `update(...)` |
| `OrbitController` | `target` `look` `distance` `min_distance` `max_distance` `zoom_speed` `zoom_per_step` · `update(...)` |
| `FollowController` | third person: `target` `target_offset` `look` `distance` `half_life` `aim` · `snap()` · `update(...)` |
| `Follow2DController` | 2D: `target` `position` `deadzone` `half_life` `z_distance` · `snap()` · `update(camera, dt)` |
| `ScreenShake` | `trauma` `decay_per_second` `max_offset` `max_roll` `frequency` `time` · `add(amount)` · `update(dt)` · `apply(camera)` |

```cpp
d1::gfx::FlyController fly;
fly.position = { 0.0f, 12.0f, 46.0f };

// Your bindings become plain numbers. This is the only place keys are named.
d1::gfx::CameraInput camera_input;
camera_input.move   = actions.axis2(input, "move_right", "move_forward");
camera_input.lift   = actions.axis(input, "move_up");
camera_input.sprint = actions.down(input, "sprint");
if (window.mouse_captured()) camera_input.look_pixels = input.mouse_delta();

fly.update(camera, camera_input, dt);
```

**Nothing here reads a keyboard.** A controller is handed numbers and the game decides where they come from. That keeps `gfx/` independent of `platform/` ([architecture rule 1](README.md#six-architectural-rules)), lets the same controller run from a keyboard, a gamepad, a replay or a test, and is why all of this is tested with no window and no driver.

**They drive a camera rather than owning one**, so a game can run a controller and then correct the result — clamp it out of a wall, add a shake — before anything is drawn. `examples/07_camera_modes` does exactly that to keep the fly camera above the floor.

`CameraInput::move` longer than 1 is **shortened to 1, not normalized**. Shortening stops holding forward and strafe together from being 1.41× faster than forward alone; not normalizing is what lets a gently-held stick stay slow.

Turning arrives as two fields because it comes in two units. `look_pixels` is how far a mouse moved *this frame* and is **not** scaled by `dt` — doing so would make aiming depend on the frame rate. `look_rate` is how far a stick is pushed *now*, and is.

**Zoom splits the same way, for the same reason.** `zoom_rate` is a key or trigger held down and is scaled by `dt`; `zoom_steps` is wheel notches that already happened this frame and is not. Getting that wrong is not subtle in the hand but is invisible in the code: scaling notches by `dt` made one wheel click worth **8 cm** at 144 fps while holding a key was worth 12 metres a second.

Pitch stops at ±89° by default. Pointed exactly along up there is no unique "right" and the view rolls on its own. A negative `mouse_sensitivity` or `stick_speed` inverts that axis, which is a real player setting rather than a trick.

`FirstPersonController::position` is **the feet**, and the camera sits `eye_height` above it, so standing on a floor or a moving platform is a matter of setting `y` rather than remembering to subtract a head. Its one real difference from `FlyController` is that movement is flat: look at the sky, hold forward, and you walk forward instead of taking off. It ignores `lift` entirely.

`OrbitController` takes where the camera looks and walks backwards from the target along it, so the distance is exact and the target is dead centre at every angle, with no spherical-coordinate formula to get a sign wrong in.

`FollowController` is orbit with two additions: the target moves, and the camera is allowed to lag behind it. The lag is the feature — a camera welded to a character transmits every twitch of their movement. It eases the *aim* rather than the position, which keeps the distance exact and the target centred while it catches up. **Call `snap()` after placing the target the first time and after any teleport**, or the camera sweeps across the world from wherever it used to be.

That easing is `damp()`, which is exactly frame-rate independent for a stationary target and very nearly so for a moving one: the lag settles at `speed × half_life / ln 2`, measured at 1.60 m at 30 fps and 1.71 m at 240 for a character at 8 m/s. Under 10% across any frame rate worth having, where the naive `camera += (target - camera) * 0.1f` is **8× apart** over the same range.

`Follow2DController`'s **deadzone** is what makes a 2D camera feel calm. The target moves freely inside the box with the camera perfectly still; only when it pushes past an edge does the camera move, and only by the overshoot, so the target ends up exactly on the boundary. The axes are independent, so leaving sideways moves only x and leaving diagonally moves both. A zero deadzone on an axis tracks exactly on that axis.

`ScreenShake` is applied **after** a controller has placed the camera, every frame. Because the controller rewrites the position each frame, the shake is a nudge rather than a drift. The displacement is `trauma` **squared** — scaling linearly makes every event feel the same size, while squaring makes half the trauma a quarter of the shake.

Its movement is noise sampled along time, not a fresh random number per frame, with a different seed per axis so the shake rattles instead of sliding along one diagonal. **`frequency` must be chosen against the lowest frame rate you care about**, which is the part that is easy to get wrong by feel: sampled faster than the frame rate can follow, the noise degenerates back into the per-frame randomness it was chosen to avoid. Measured at 60 fps, neighbouring samples are 0.24 apart at 7 Hz, 0.53 apart at 18 Hz, and pure randomness is 0.66 — so 18 Hz at 60 fps is barely better than random. Hence the default of 7.

Its zoom **multiplies the distance rather than adding to it**, so a notch is the same proportion wherever you are — about 12% by default, which is 45 metres of travel at 400 m and 20 cm at 2 m. A fixed number of metres per notch cannot serve a 1-to-500 range: big enough to be useful when far away is a jump when close. Holding `zoom_rate` is frame-rate independent for free, since composing the multiply is the same as one multiply over the whole time. With the shared `LookAngles`, pushing the mouse up looks up, which swings the camera *below* what it orbits; a negative `look.mouse_sensitivity` gives the opposite feel.

## `gfx/debug_draw.h`

Wireframe lines for the things you cannot otherwise see. Queue during a frame, draw once at the end.

| | |
|---|---|
| `DebugDraw::create()` | Builds the shader and buffer. Needs a GL context |
| `DebugDraw::line(from, to, colour)` | |
| `DebugDraw::box(aabb, colour)` · `box(obb, colour)` | Twelve edges |
| `DebugDraw::sphere(sphere, colour, segments = 24)` | Three rings, one per axis |
| `DebugDraw::capsule(capsule, colour, segments = 16)` | Two caps and four shaft lines |
| `DebugDraw::ray(ray, length, colour)` | Rays are infinite; screens are not |
| `DebugDraw::triangle(tri, colour)` | |
| `DebugDraw::axes(origin, rotation, size)` · `axes(transform, size)` | Red/green/blue down X/Y/Z |
| `DebugDraw::grid(extent, spacing, colour)` | A ground plane to judge scale against |
| `DebugDraw::frustum(camera, distance, colour)` | A camera's own volume, as twelve lines |
| `DebugDraw::flush(camera)` | Draws everything queued and empties the queue |
| `DebugDraw::clear()` · `queued_lines()` · `vertices()` · `ok()` | |
| `DebugDraw::state` | A public `RenderState` — depth-tested by default |
| `struct DebugVertex` | `position` and `colour` |

```cpp
d1::gfx::DebugDraw debug;
debug.create();                       // once, after a Window exists

debug.box(bounds, { 1.0f, 0.0f, 0.0f });
debug.sphere(hit, { 0.0f, 1.0f, 0.0f });
debug.frustum(frozen_camera, 150.0f, { 1.0f, 0.85f, 0.2f });
debug.flush(camera);                  // one upload, one draw call
```

Queuing touches no OpenGL — it is a few vector pushes — so it is cheap enough to leave inside a loop over a scene. However many shapes were queued, the flush is **one buffer upload and one draw call**.

**`frustum()` takes a Camera rather than a `Frustum`, and the distance is not optional.** Six planes have forgotten whether they came from a perspective or an orthographic projection, and the two draw differently — a wedge against a box. The distance is required because this engine's perspective has its far plane at infinity, so there is no far end to find: unprojecting the far clip corners returns points a million metres away, which is a clamp rather than a corner. Passing a *copy* of a camera is also how a frozen frustum gets drawn after the live camera has moved on, which is what `examples/07_camera` does.

The default `state` tests depth, so a line behind a wall is hidden by it. That is usually right — a debug shape that ignores the world cannot be judged against it — but set `state.depth_test = DepthTest::Always` to see a shape through solid geometry.

**This is ours, not ImGui's.** Debug *UI* — windows, sliders, plots — is Dear ImGui's job, and anything a player sees is `d1/ui/`. Lines in the world are rendering, and [the design rules](README.md#what-no-engine-means-here) say that if it affects how a game looks, we wrote it. It also means debug draw needs no dependency at all, which is why it arrived before ImGui rather than after.

## `gfx/texture.h`

An image in GPU memory, and the rules for reading it.

| | |
|---|---|
| `Texture2D::create(desc)` | Allocates without filling — what a render target wants |
| `Texture2D::from_pixels(desc, pixels)` | Allocates and fills, and generates mipmaps if the description asked for them |
| `Texture2D::upload_region(x, y, w, h, pixels, source_row_pixels = 0)` | One rectangle of level 0. **`source_row_pixels` is the stride of the source** — leave it zero only for a tightly packed image |
| `Texture2D::upload(pixels)` | Replaces the whole of level 0. Tightly packed, matching the format |
| `Texture2D::generate_mipmaps()` | Fills every smaller level from level 0, on the GPU |
| `Texture2D::bind(unit)` | Makes it readable as texture unit `unit` |
| `Texture2D::width()` · `height()` · `format()` · `id()` · `ok()` | |
| `struct TextureDesc` | `width` `height` `format` `min_filter` `mag_filter` `wrap_s` `wrap_t` `swizzle` `mipmaps` |
| `enum class TextureFormat` | `R8` `RG8` `RGBA8` `SRGB8A8` `R16F` `RGBA16F` `R32F` `RGBA32F` `Depth16` `Depth24` `Depth32F` |
| `enum class Filter` | `Nearest` (hard edges, pixel art, data) · `Linear` |
| `enum class Wrap` | `Repeat` · `MirroredRepeat` · `ClampToEdge` |
| `enum class Swizzle` | `None` · `RedAsAlpha` — a one-channel mask read as `(1, 1, 1, r)` |
| `mip_levels(w, h)` | How many levels an image of that size has, counting the full-size one |
| `is_depth_format(format)` | |

```cpp
auto texture = d1::gfx::Texture2D::from_pixels(
    { .width = 256, .height = 256,
      .format     = d1::gfx::TextureFormat::RGBA8,
      .min_filter = d1::gfx::Filter::Linear,    // trilinear, since mipmaps are on
      .mag_filter = d1::gfx::Filter::Nearest,   // crisp up close
      .mipmaps    = true },
    pixels.data());

shader.set("u_texture", 0);   // a sampler is set to the unit NUMBER
texture.bind(0);              // and the texture is bound to that unit
```

**A sampler uniform is set to a unit number, not to a texture.** Those are two separate calls and forgetting the first is how a shader ends up reading unit 0 when the texture is on unit 3.

Storage is immutable — the size and format are fixed at creation, which is not a restriction worth minding, since a texture that changes size is a new texture. Mipmaps are the setting worth understanding: without them a texture drawn smaller than itself crawls and sparkles as the camera moves, because which pixels get dropped keeps changing. They cost a third more memory.

Loading an image *file* is not here — that belongs to `assets/`, and this is the GPU side.

**`Swizzle::RedAsAlpha` is what lets a one-channel texture be drawn by an ordinary shader.** A single-channel texture is read as `(r, 0, 0, 1)` by default, which is almost never what one is *for*: a coverage mask — a glyph, a stencil, a distance field — wants to come out white with the coverage in alpha so that blending does the right thing. That is one GL call at creation, and it is why [GlyphAtlas](#render2dglyph_atlash) needs no shader of its own and text batches together with sprites.

**`upload_region`'s `source_row_pixels` is the one argument here worth a warning.** Zero means the source is tightly packed — row 1 begins `width` pixels after row 0 — which is what a standalone image looks like. Anything else means the region is a window onto a *larger* image, such as a glyph rasterised straight into the middle of an atlas, and then the rows are that image's width apart. Left at zero for a windowed source it reads `width * height` bytes straight off the pointer, so row 0 is right and every row after it is whatever followed in memory. That bug is invisible to the tests, which have no GL context, and it is intermittent on screen: any full re-upload — a growing atlas does one — quietly repairs everything uploaded before it, so only what arrived since the last one looks wrong. Found exactly that way in `examples/12_text`.

## `gfx/framebuffer.h`

Somewhere to draw that is not the window. The result lands in a texture.

| | |
|---|---|
| `Framebuffer::create(desc)` | |
| `Framebuffer::bind()` | Draws go here, **and** the viewport is set to its size |
| `Framebuffer::bind_default(w, h)` | Back to the window; the size has to be given |
| `Framebuffer::colour_texture()` · `depth_texture()` | Valid while the Framebuffer is alive |
| `Framebuffer::width()` · `height()` · `id()` · `ok()` | `ok()` is false if the driver rejected the attachments; the reason is logged |
| `struct FramebufferDesc` | `width` `height` `colour` `has_colour` `depth` `has_depth` `filter` |

```cpp
auto target = d1::gfx::Framebuffer::create(
    { .width = 1280, .height = 720, .depth = d1::gfx::TextureFormat::Depth32F });

target.bind();                         // render the scene into it
draw_everything();

d1::gfx::Framebuffer::bind_default(window.width(), window.height());
target.colour_texture().bind(0);       // then read it back as a texture
draw_fullscreen_pass();
```

Every second pass over a frame is built on this: bloom, tone mapping, shadow maps, reflections, a minimap. `has_colour = false` gives the depth-only target a shadow map needs.

It is also **where reversed-Z stops being a convention and starts paying.** A window's depth buffer is fixed-point, and reversing a fixed-point buffer changes nothing. With `Depth32F`, precision at 20 km goes from one step per 238 metres to one step per 2.4 millimetres — `examples/05_texture` draws both side by side.

## `gfx/render_state.h`

The switches that decide how a draw turns triangles into pixels, set as one value rather than one at a time.

| | |
|---|---|
| `struct RenderState` | `depth_test` `depth_write` `cull` `front_face` `blend` `scissor` + rectangle |
| `apply(state)` | Applies every field, unconditionally |
| `opaque_state()` | Depth on and written, back faces culled, no blending — the default |
| `transparent_state()` | Depth tested but **not** written, no culling, alpha blended |
| `clear(colour)` | Clears colour and depth, having first switched depth writing on and the scissor off. **Use this, not `glClear`** |
| `enum class DepthTest` | `Off` `Less` `LessEqual` `Greater` `GreaterEqual` `Equal` `Always` |
| `enum class CullMode` | `None` `Back` `Front` |
| `enum class Winding` | `CounterClockwise` (the convention here) · `Clockwise` |
| `enum class BlendMode` | `None` `Alpha` `PremultipliedAlpha` `Additive` `Multiply` |

```cpp
d1::gfx::apply(d1::gfx::opaque_state());
draw_the_world();

d1::gfx::apply(d1::gfx::transparent_state());
draw_the_glass();
```

**`DepthTest::Greater` is the default**, because reversed-Z puts nearer things at larger depth values. `Off` means no depth writing either — OpenGL stops updating the depth buffer entirely when the test is disabled, whatever the mask says. Use `Always` for a pass that should write depth while passing everything.

**A state with `depth_write = false` stops the next `glClear` from clearing depth.** `glClear(GL_DEPTH_BUFFER_BIT)` is masked by `glDepthMask` exactly like a draw is, so a frame that ends with an overlay — a crosshair, a HUD marker, anything drawn over the scene — leaves the mask off, and the next frame's clear silently does nothing. Under reversed-Z, where a fragment must be *greater* than what is stored to pass, the stale depth buffer then rejects almost the whole scene: the window goes black while every object is still being submitted, with no GL error. The scissor rectangle clips a clear the same way, so a leftover one clears part of the screen and leaves the rest. `clear()` exists so that neither is possible: it switches depth writing on and the scissor off, then clears. Both cost an afternoon in `examples/07_camera` before it existed. It guards only what *draws* disturb — the value depth is cleared *to* stays owned by [`gfx/depth.h`](#gfxdepthh).

`apply()` does not track what OpenGL was already set to and skip redundant calls. That optimisation belongs in a renderer that knows the order its draws happen in; here it would be a hidden cache that goes wrong the first time something sets state behind its back.

## `gfx/depth.h`

| | |
|---|---|
| `enable_reversed_z()` | Applies the three settings reversed-Z needs. Call once, after a `Window` exists. False means the driver is older than GL 4.5 and nothing was applied. Failure is logged; success is silent, since this is also how a pass that used another convention gets back |

**1.0 is the near plane, 0.0 is infinitely far.** The consequence to remember: geometry written straight into clip space — a fullscreen quad — needs `z = 1.0`, because the `z = 0.0` every tutorial uses sits behind the cleared depth buffer and is never drawn.

The three settings (`glClipControl`, `glDepthFunc(GL_GREATER)`, `glClearDepth(0.0)`) all fail silently and only work together, which is why they are one function rather than three calls to remember. Pairs with `perspective()` in [`math/mat.h`](#mathmath), which is reversed-Z with an infinite far plane.

## `gfx/camera.h`

A point of view: where it is, which way it faces, what lens it looks through — and the four things a game asks of that.

| | |
|---|---|
| `Camera()` | At the origin, looking down -Z, 60° lens, sized for 1280×720. Every default is meant to be replaced; the point is that a fresh camera already produces usable matrices |
| `Camera::set_position(p)` · `position()` | |
| `Camera::set_orientation(q)` · `orientation()` | Normalized on the way in |
| `Camera::look_at(target, up = axis::up)` | `up` is a hint, not a guarantee — looking straight down, no orientation can honour it |
| `Camera::forward()` · `right()` · `up()` | The camera's own axes in world space. `forward` is **-Z** |
| `Camera::set_perspective(fov_y, near = 0.1f)` | `fov_y` is **vertical**, in radians |
| `Camera::set_orthographic(half_height, near, far)` | `half_height` is how much world fits between the centre of the screen and its top edge |
| `Camera::set_fov_y(r)` · `set_near_plane(n)` · `set_far_plane(f)` · `set_half_height(h)` | Change one thing without restating the rest |
| `Camera::projection_mode()` · `fov_y()` · `near_plane()` · `half_height()` | |
| `Camera::far_plane()` | The orthographic far plane, or **infinity** in perspective — which is the literal truth, not a placeholder |
| `Camera::set_viewport(w, h)` · `viewport_width()` · `viewport_height()` · `aspect()` | Both clamped to at least 1, because a minimised window reports zero |
| `Camera::view()` · `projection()` · `view_projection()` · `inverse_view_projection()` | Cached, rebuilt by the setters |
| `Camera::frustum()` | The six planes, for culling. Pull it out once per frame, not inside the loop |
| `Camera::world_to_screen(world, out)` | **Returns false when the point is behind the camera**, leaving `out` untouched |
| `Camera::screen_to_world(screen, depth)` | Depth 1 is the near plane |
| `Camera::ray_from_screen(screen)` | The ray under a pixel — hand it to `raycast()` |
| `enum class Projection` | `Perspective` `Orthographic` |

```cpp
d1::gfx::Camera camera;
camera.set_perspective(d1::radians(65.0f), 0.1f);
camera.set_viewport(window.width(), window.height());
camera.set_position({ 0.0f, 14.0f, 70.0f });
camera.look_at(d1::axis::zero);

material.set("u_mvp", camera.view_projection() * model);

// What is under the cursor?
const d1::RayHit hit = d1::raycast(camera.ray_from_screen(input.mouse_position()), box);

// Where on screen is that thing in the world?
d1::Vec3 pixel;
if (camera.world_to_screen(enemy_position, pixel)) draw_health_bar(pixel.x, pixel.y);

// What is worth drawing at all?
const d1::Frustum frustum = camera.frustum();
for (const Box& box : scene) if (d1::overlaps(frustum, box.bounds)) draw(box);
```

**Screen coordinates are pixels from the top-left**, the same convention `Input::mouse_position()` reports and `ortho_2d()` draws in. No call site should ever flip a Y; the flip lives in the camera, once.

**Both projections are reversed-Z.** Perspective gets it from [`perspective()`](#mathmath), which also puts the far plane at infinity. Orthographic gets it here, by handing `ortho()` its near and far the other way round. Neither is exposed as a choice: the depth buffer is configured once and globally by [`gfx/depth.h`](#gfxdepthh), and a camera using the conventional convention would render inside out with no error at all.

**A point behind the camera cannot be put on screen, and `world_to_screen`'s return value is the only thing that says so.** Projecting divides by `w`, which is negative behind the eye — so the divide lands the point *inside* the screen, mirrored through the centre. Nothing looks wrong until a marker for something behind the player floats over the middle of the view. Checking the return value is not optional.

`world_to_screen`'s `out` carries pixels in `x` and `y` and reversed-Z depth in `z`, so two points can be compared for which is nearer: **larger depth is closer**.

The rays from `ray_from_screen` start on the near plane rather than at the camera, because that is where being visible starts. In perspective they fan out from the eye; in orthographic they are parallel and it is the origins that differ.

It is pure maths and touches no OpenGL, so it needs no window — which is why nearly all of it is tested rather than looked at. It lives in `gfx/` because a lens and a viewport are rendering ideas, and because that is where a renderer will look for it. `CameraController`, which drives one of these from input, is next; a camera does not read a keyboard.

---

# render2d

Drawing in two dimensions. Depends on `gfx/` for the GPU and on `math/`, and on nothing above it — a 2D game links `d1` without dragging in the 3D renderer.

Everything that *decides* anything here is a free function over plain data, so the ordering, the batching and the geometry are all tested with no window; only the GL wrappers need one.

## `render2d/sprite_batch.h`

Textured quads, queued freely and drawn in as few calls as possible without changing what you see.

| | |
|---|---|
| `struct Sprite` | `texture` `centre` `size` `uv_rect` `colour` `rotation` `layer` `flip_x` `flip_y` |
| `SpriteBatch::create(initial_capacity = 2048)` | Loads the shader and allocates the buffers. Needs a GL context |
| `SpriteBatch::draw(sprite)` | Queues one. No GL calls, so it is cheap from a loop over a scene. **A null texture is dropped** |
| `SpriteBatch::flush(view_projection, blend = Alpha)` | Sorts, batches, uploads, draws, and empties the queue |
| `SpriteBatch::flush(camera, blend = Alpha)` | The same, from a `gfx::Camera` |
| `SpriteBatch::clear()` | Throws the queue away undrawn |
| `SpriteBatch::queued()` · `capacity()` · `ok()` | |
| `SpriteBatch::queued_sprites()` | What is queued, read-only, until the next draw or flush. **Counting is not seeing** — the tilemap's tests could count the sprites a map queued but not look at them, so two mutations drew the wrong picture at exactly the right count |
| `SpriteBatch::last_draw_calls()` · `last_sprites()` | What the last flush did. The ratio is the whole point of the class |
| `min_layer` · `max_layer` · `layer_count` | −256, 255, 512 |

```cpp
d1::render2d::SpriteBatch batch;
batch.create();

// ... each frame:
batch.draw({ .texture = atlas.texture(),
             .centre  = { 100.0f, 80.0f },
             .size    = { 32.0f, 32.0f },
             .uv_rect = atlas.uv(3),
             .layer   = 2 });
batch.flush(d1::ortho_2d(float(window.width()), float(window.height())));
```

**Why it exists, in one number.** 20,000 sprites drawn one call each with a texture bind between them take **12.7 ms** on this machine; the same 20,000 in a single call take **0.22 ms**. The geometry is irrelevant — 40,000 triangles is nothing — so the entire job is collapsing draw calls.

### What decides draw order

Alpha blending is order-dependent: `src*a + dst*(1-a)` gives a different pixel if two overlapping sprites swap. So nothing here is ever reordered to make a batch longer, and draw order belongs to the game:

1. **Layer first**, lower drawing earlier.
2. **Submission order within a layer**, because the sort is stable — so "drawn later is on top" holds, which is the one rule everybody expects of a 2D renderer.
3. **Merging only inside that order**: a run of *neighbouring* sprites sharing a texture becomes one draw call. The same texture returning later does not rejoin an earlier run.

Which means the thing that makes batches long is not the batcher but putting the sprites in one texture — see [`render2d/texture_atlas.h`](#render2dtexture_atlash).

**`layer` is a bounded range because the sort is a counting sort.** One pass to count, a prefix sum, one pass to place: stable by construction, and measured **7x** faster than `std::stable_sort` at 20,000 sprites and **2.8x** at 100. It wins at every size tried, so there is no "sort only if it is worth it" branch. A layer outside −256..255 is **clamped**, not dropped — a sprite in the wrong layer is visible and fixable, where a missing one looks like a bug somewhere else.

**Blend mode is per flush, not per sprite.** Changing it mid-run would cost a draw call per change, and hiding that inside `draw()` would make a one-word difference between two sprites cost 57x silently. A frame wanting two modes queues and flushes twice.

**Depth testing is off for this pass**, so the engine's reversed-Z convention does not enter into 2D at all: order is what the layer sort decided. Culling is off too, because a quad has no inside.

### The parts with no OpenGL in them

Tested with no window, and useful on their own.

| | |
|---|---|
| `pack_colour(colour)` | `Vec4` 0..1 to four bytes, **rounded**, in r,g,b,a order |
| `sort_by_layer(sprites, scratch)` | Counting sort, stable within a layer. `scratch` is reused across frames |
| `find_runs(sprites, out)` | Where the draw calls fall. Skips null textures, and a skipped one ends a run |
| `write_quad(sprite, out[4])` | The four corners: top-left, top-right, bottom-right, bottom-left |
| `write_quad_indices(first_vertex, out[6])` | `0,1,2, 2,3,0` offset by the quad's first vertex |
| `struct SpriteVertex` | `position` `uv` `colour` — 20 bytes, colour packed |
| `struct SpriteRun` | `first` `count` `texture` |

`centre` is the middle of the sprite, not a corner, because rotation turns about it and flipping is then symmetric; a game thinking in top-left corners adds half the size. `rotation` is radians turning +x toward +y — counter-clockwise on screen with a y-up camera, clockwise under `ortho_2d()`, whose y points down. **Rotation of exactly zero takes a separate path** that skips the sin and cos, measured 5x cheaper; the two paths are otherwise identical, which is why no test can tell them apart.

`flip_x` and `flip_y` swap texture coordinates rather than corners, so a character turning around does not also move.

**A quad is four vertices and a shared static index buffer**, not six vertices. Measured **2.25x** faster than six — more than the saved bytes alone explain, since four vertices is also two fewer vertex shader invocations. The index pattern never changes, so it is built once at `create()` and rebuilt only when capacity grows, which doubles.

Its shader is `assets/shaders/sprite.vert` and `.frag`. Per-sprite values arrive as vertex attributes and never as uniforms — a uniform would have to be set *between* sprites, which is the cost this whole system exists to avoid.

## `render2d/texture_atlas.h`

A texture's sub-rectangles, and the texture coordinates they become.

| | |
|---|---|
| `struct AtlasRegion` | `x` `y` `width` `height`, in pixels **from the top-left** |
| `TextureAtlas::from_grid(width, height, cell_w, cell_h)` | A sprite sheet, as arithmetic. No texture needed |
| `TextureAtlas::from_grid(texture, cell_w, cell_h)` | The same, taking the size off a texture and attaching it |
| `TextureAtlas::from_texture(texture)` | One region covering everything |
| `TextureAtlas::from_size(width, height)` | Empty; regions added by hand |
| `TextureAtlas::set_texture(texture)` | Attaches it. **Logs if its size is not what the atlas was laid out for** |
| `TextureAtlas::add(region)` | Appends, returns its index. Overlapping regions are legal |
| `TextureAtlas::uv(index)` | The coordinates, **inset half a texel**. The one to use |
| `TextureAtlas::uv_exact(index)` | The region's exact edges, un-inset |
| `TextureAtlas::region(index)` · `count()` · `empty()` | |
| `TextureAtlas::columns()` · `rows()` | Non-zero only for a `from_grid()` atlas |
| `TextureAtlas::texture()` · `texture_width()` · `texture_height()` | The atlas does not own the texture |

```cpp
d1::render2d::TextureAtlas sheet = d1::render2d::TextureAtlas::from_grid(texture, 16, 16);
batch.draw({ .texture = sheet.texture(), .uv_rect = sheet.uv(7), /* ... */ });
```

Cells run left to right and then top to bottom. A cell that would hang off the right or bottom edge is **not** a cell, so a 30×30 sheet with 16×16 cells holds one rather than four. An index outside the atlas returns the whole texture — obviously wrong on screen, rather than reading past the end of a vector.

### The half-texel inset

A region covering texels 0..15 of a 32-wide texture does **not** run from `u=0` to `u=16/32`. OpenGL puts texel centres at `(i + 0.5) / width`, so `u = 16/32` lands exactly on the boundary between texel 15 and texel 16 — and a linear sample of a boundary is half of each side. Texel 16 belongs to the *next* sprite, so the edge of every region comes out mixed with its neighbour.

Measured by reading the pixels back off the GPU, on a 256-pixel quad of a 32-pixel cell whose neighbour is a different flat colour:

| | worst contamination | columns affected |
|---|---|---|
| `uv_exact()` | **44%** the neighbour's colour, at the last column | 4 |
| `uv()` | none anywhere in the quad | 0 |

The stripe is **half a texel wide**, whatever the magnification — four pixels at 8x above, and at 1:1 the single edge pixel of every tile coming out nearly half wrong. That is the seam that makes a tilemap look broken.

`uv()` therefore insets, landing on the centres of the first and last texels. A one-texel region collapses to a single point, which is right: there is one texel and the whole region is its centre. `uv_exact()` is for the cases with nothing to bleed in from — a region covering the whole texture — or with no averaging to do, which is `Filter::Nearest` at 1:1.

**Regions are pixels from the top-left, and v grows downward** through the rows as they were uploaded. Paired with `ortho_2d()`, whose y also points down, a sheet comes out the right way up with no flipping anywhere.

**The size is a number here, not a texture.** An atlas is built from a width and a height; attaching the texture is separate. That is what lets every line of the arithmetic be tested with no window — the same reasoning that keeps OpenGL out of `gfx::Camera` — and it is what an asset pipeline wants, since it knows a sheet's layout before the pixels reach the GPU.

**Loading and packing images is not here.** An atlas built from separate PNGs needs image decoding, which is `stb_image` at step 19, and a packer only makes sense once there are images to pack. Naming regions belongs with the asset registry for the same reason.

## `render2d/font.h`

A `.ttf` file, as numbers and small grey bitmaps.

| | |
|---|---|
| `Font::from_file(path)` | Reads it and takes ownership of the bytes |
| `Font::from_memory(data, bytes)` | **Copies** them, because stb_truetype reads from them for the font's whole life |
| `Font::ok()` · `font_count()` · `data()` | |
| `Font::metrics(pixel_height)` | `FontMetrics`: `scale` `ascent` `descent` `line_gap` `line_height` |
| `Font::glyph_index(codepoint)` | The font's own index, or **0 — the missing-glyph box** |
| `Font::glyph_metrics(glyph, scale)` | `GlyphMetrics`: `advance`, the box `box_x0` `box_y0` `box_x1` `box_y1`, and `width()` `height()` `blank()` |
| `Font::kerning(first, second, scale)` | How much closer the second sits. Usually zero or negative |
| `Font::rasterise(glyph, scale, out, w, h, stride)` | One byte of coverage per pixel, `stride` bytes between rows |

```cpp
d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
const auto metrics = font.metrics(16.0f);
const int  glyph   = font.glyph_index('A');       // look the codepoint up once
const auto box     = font.glyph_metrics(glyph, metrics.scale);
```

**A pixel height is ascent to descent, not an em size.** `metrics(24)` gives a font whose tallest letter to lowest tail spans exactly 24 pixels — measured against the font rather than assumed, because the em-size reading is larger by the line gap and every line of text would sit slightly too close to the last.

**The descent is negative** and a glyph's box is measured from the **baseline** with y growing downward, so `box_y0` is negative for anything reaching above the line. A capital letter has a negative top and a bottom at zero; `g` has a positive bottom. Reading either backwards draws every line one line out.

**`blank()` is a real case, not an error.** A space has an advance and no bitmap at all — a 0×0 box — so nothing should try to allocate a rectangle for it.

**No OpenGL and no layout**, so all of it is tested with a real font and no window. That is also what lets [text.h](#render2dtexth) lay out a string before there is a window at all.

**`stb_truetype` does no range checking on the offsets inside a font file**, by its own documentation, so a deliberately corrupt font can make it read arbitrary memory. Fine for fonts shipped with a game. A game loading a font from anywhere a player controls needs something else, or a sandbox.

## `render2d/glyph_atlas.h`

Every glyph anyone has asked for, in one texture.

| | |
|---|---|
| `GlyphAtlas::create(initial_size = 256, max_size = 4096)` | Needs a GL context. Doubles when full |
| `GlyphAtlas::glyph(font, pixel_height, codepoint)` | The glyph, rasterising and packing it on first use. Null only if the font is unusable or the atlas cannot grow |
| `GlyphAtlas::texture()` | What goes into a `Sprite` |
| `GlyphAtlas::size()` · `glyph_count()` · `growths()` · `occupancy()` | |
| `GlyphAtlas::clear()` | Throws every cached glyph away |
| `struct Glyph` | `uv` `size` `offset` `advance` `index` `blank` |
| `ShelfPacker::reset(w, h)` · `place(w, h, out)` | The packer, with no OpenGL in it |
| `ShelfPacker::width()` · `height()` · `used_height()` · `shelf_count()` · `occupancy()` | |
| `struct PackedRect` · `struct Shelf` | |

**Glyphs arrive on demand and nothing is declared up front** — no character set, no list of sizes. The first time anything asks for `ä` at 19 pixels it is rasterised and packed; after that it is a lookup. The alternative, baking a declared range at load, is simpler and fails the first time a game shows a name it did not anticipate.

**Packing is shelves, and first fit.** Rows of a fixed height filled left to right; a glyph takes the first shelf it fits on and opens a new one below if none does. Best fit — the shelf wasting the least height — was written, measured and deleted: occupancy came out **identical**, at 82% for one text size, 72% for two and 62% for a spread of 8 to 48 pixels. Glyphs of one size are nearly one height, so the first shelf that fits usually is the tightest.

**Growing repacks and blits rather than rasterising again.** The whole atlas is kept CPU-side, one byte a pixel, so doubling means repacking the rectangles and copying the pixels across — and every cached uv is recomputed, because they all point at the wrong place afterwards. Proved before it was written: 4,000 glyphs and four growths to 2048², with every glyph's pixels still intact.

**One channel, read as white.** A glyph is coverage, so the texture is `R8` — an eighth of RGBA — created with `Swizzle::RedAsAlpha` so a shader sees `(1, 1, 1, coverage)`. That is what lets [SpriteBatch](#render2dsprite_batchh)'s ordinary shader draw text with no special case, and lets text batch together with sprites.

The pointer `glyph()` returns stays valid until `clear()`: an `unordered_map` keeps references to its elements alive across insertion and rehashing.

## `render2d/text.h`

A string on screen: where each letter goes, wrapped, aligned, and queued as quads.

| | |
|---|---|
| `struct TextStyle` | `font` `pixel_height` `colour` `layer` `line_spacing` `wrap_width` `align` |
| `struct TextMetrics` | `width` `height` `lines` `first_baseline` |
| `struct PlacedGlyph` | `codepoint` `centre` `size` `line` |
| `enum class Align` | `Left` `Centre` `Right` |
| `decode_utf8(text, cursor)` | The next codepoint, advancing `cursor`. **Always advances**, even on rubbish |
| `utf8_length(codepoint)` | 1 to 4, or 0 for a value no valid UTF-8 can hold |
| `layout_text(style, text, out)` | Where every glyph goes, relative to the block's top-left |
| `measure_text(style, text[, scratch])` | The measurements alone |
| `draw_text(batch, atlas, style, top_left, text[, scratch])` | Lays out and queues it |

```cpp
d1::render2d::TextStyle style{ .font = &font, .pixel_height = 18.0f };
d1::render2d::draw_text(batch, atlas, style, { 40.0f, 40.0f }, "Hello");

style.wrap_width = 300.0f;
style.align      = d1::render2d::Align::Centre;
const auto metrics = d1::render2d::draw_text(batch, atlas, style, { 40.0f, 80.0f }, paragraph,
                                             scratch);
```

**The position is the top-left of the block**, not the baseline — a baseline is what a font cares about, a corner is what a screen layout cares about. `TextMetrics::first_baseline` gives the other one.

**Layout needs a Font and nothing else.** No atlas, therefore no OpenGL: every number it uses comes from the font, and the atlas only knows where in a texture a glyph ended up, which is a drawing concern. So the whole of layout is tested with a real font and no window, measuring a string rasterises nothing, and text can be laid out before there is a window.

**Measuring and drawing are the same walk.** `measure_text` calls `layout_text` and keeps only the metrics. Two implementations of "how wide is this string" drift, and when they drift, centred text sits slightly off and nothing looks broken enough to investigate.

**Layout goes word by word, not letter by letter.** A word is gathered with each glyph's offset from the word's own start and only then asked whether it fits. Deciding per letter means discovering halfway through a word that it must move, and moving it means undoing placements already made — which is where the first version of this went wrong and why it was rewritten.

**`line_spacing` defaults to 1.2 because many fonts declare no line gap** — DroidSans among them — so at 1.0 consecutive lines touch exactly.

**`Align` centres within the text block, not around the anchor — so centring one line needs a `wrap_width`.** With no wrap width the block *is* the widest line, so a single-line string has zero slack, shifts by nothing, and stays flush left at the position given. That is the right behaviour for centring several lines against each other and it is a trap for the commoner case, "put this heading in the middle of that panel". To do that, pass the panel's width as `wrap_width` and anchor at the panel's **left edge**:

```cpp
// Centre a heading on panel_centre_x, in a panel panel_w wide.
d1::render2d::draw_text(batch, glyphs,
                        { .font = f, .pixel_height = 34.0f, .wrap_width = panel_w,
                          .align = d1::render2d::Align::Centre },
                        { panel_centre_x - panel_w * 0.5f, y }, "options");
```

Found at step 20b by measuring pixels in a screenshot of `20_game`, not by looking at it: every "centred" heading in that example — including the two written at step 20a — began at exactly the panel's centre and ran off to the right, and it looked plausible enough that nobody had questioned it. Nothing in the engine was wrong and no test could have failed, because the API did what it documents. `20_game` now has a `text_centred()` helper that takes the box, and it is the shape a game wants.

**A word wider than `wrap_width` overflows rather than being cut**, on a line of its own. **A trailing space never pushes a line down**, because wrapping is decided when a *word* is committed and a space only moves the pen. **Alignment slack is clamped at zero**: a line's width is measured in advances while wrapping is decided on ink, so a line can finish a shade past the wrap width, and a negative slack would shove centred text out through the left edge of its own box.

**Blank glyphs are not placed**, so the `PlacedGlyph` list is exactly the quads that will be drawn. A non-breaking space therefore advances the pen, draws nothing, and does not break a line.

**Bad UTF-8 always advances the cursor.** A decoder that can return without moving turns a corrupt string into a hang. Overlong encodings and anything past U+10FFFF come back as U+FFFD rather than being decoded — an overlong form is the classic way a filter gets walked past.

**Line breaking is spaces and tabs only**, which is wrong for Chinese and for hyphenated words. Proper breaking is the Unicode algorithm and is a project of its own.

## `render2d/shape_renderer.h`

Circles, rectangles, rounded rectangles, lines and polygons — filled or outlined, anti-aliased at any zoom, and all of them one draw call.

| | |
|---|---|
| `struct ShapeStyle` | `colour` `layer` `stroke` — **`stroke <= 0` fills**, so the default is filled |
| `ShapeRenderer::create(initial_capacity = 4096)` | Loads the shader and allocates the buffers. Capacity is in *vertices*. Needs a GL context |
| `ShapeRenderer::circle(centre, radius, style)` | A radius of zero or less draws nothing |
| `ShapeRenderer::rect(centre, size, style, corner_radius = 0, rotation = 0)` | `corner_radius` is **clamped to half the smaller side**; `rotation` is radians, +x toward +y |
| `ShapeRenderer::line(from, to, thickness, style)` | A capsule: round caps, so the ends stick out by half the thickness. `from == to` is a dot |
| `ShapeRenderer::polygon(points, style)` | Filled and **hard-edged**, or outlined when `style.stroke > 0`. Fewer than three points draw nothing |
| `ShapeRenderer::polyline(points, thickness, closed = false, style)` | One capsule per segment. `style.stroke` is ignored; `thickness` is the width |
| `ShapeRenderer::flush(view_projection, viewport_width, viewport_height, blend = Alpha)` | Sorts, builds, uploads, draws, and empties the queue |
| `ShapeRenderer::flush(camera, blend = Alpha)` | The same, from a `gfx::Camera`, which knows its own viewport |
| `ShapeRenderer::clear()` | Throws the queue away undrawn |
| `ShapeRenderer::queued()` · `capacity()` · `ok()` | |
| `ShapeRenderer::last_draw_calls()` · `last_shapes()` · `last_vertices()` | What the last flush did. `last_draw_calls()` is 0 or 1 |
| `shape_min_layer` · `shape_max_layer` · `shape_layer_count` | −256, 255, 512 — the same range as a sprite's |
| `shape_aa_pixels` | 2.0 — how far past the shape its quad reaches, in pixels |

```cpp
d1::render2d::ShapeRenderer shapes;
shapes.create();

// ... each frame:
shapes.circle({ 100.0f, 80.0f }, 24.0f, { .colour = red, .layer = 2 });
shapes.rect({ 200.0f, 80.0f }, { 120.0f, 40.0f }, { .colour = blue }, 8.0f);
shapes.line({ 0.0f, 0.0f }, { 50.0f, 50.0f }, 2.0f, { .colour = white });
shapes.flush(d1::ortho_2d(float(window.width()), float(window.height())),
             window.width(), window.height());
```

### Every shape is a rounded box

One distance function covers all of them, which is why the shader has no branch over shape type:

| | `box` | `radius` |
|---|---|---|
| circle, radius *R* | `(0, 0)` | *R* |
| rounded rect, corner *c* | half size − *c* | *c* |
| plain rect | half size | 0 |
| line, thickness *t* | `(half length, 0)` | *t*/2 |

A zero-length line comes out as a dot without a special case, and `rect()` asked for more rounding than it can hold gives a capsule rather than a shape turned inside out.

A **polygon is the exception**: it has no closed-form field, so it is triangulated by ear clipping and its triangles are drawn solid. They still ride the same batch — their vertices claim to be a billion units inside a box, so the coverage saturates and the shader needs no mode flag. **Their edges are hard.** To soften one, stroke the same outline in the same colour afterwards; it costs one more call into the same batch.

### Why this rather than triangles

This was the design question of step 13, and it was settled by measurement. Tessellating would have let shapes batch *with* sprites and text, which is a real attraction.

- **Matching this edge costs about 100x the vertices.** Against ground truth — a 200-pixel circle, 32×32 supersampled — the field is off by at most **0.044** of a pixel's coverage on **four** vertices. A fan needs **385** to reach 0.048. A one-pixel outline needs 384 and never gets there, plateauing at 0.082 against this one's 0.074.
- **A flush costs 4.3 µs**, fitted over 1 to 256 flushes. Worth knowing because the plan expected 0.63 µs — that figure, from step 11, is the marginal cost of an extra *draw call inside* a flush, not of a flush. Seven times out.
- **So the trade is 4.3 µs against 22.** Drawing the same picture both ways, with the fan's segment count chosen per radius so it is not over-tessellated, the fan is 1.3x slower at ten small circles and **6.1x** slower at two hundred medium ones — 0.716 ms against 0.117 ms, and 936 KB a frame of vertices against 78 KB.

Shapes therefore do **not** merge with sprites or text. They merge with each other: a frame of a thousand shapes is one draw call, and a frame that interleaves shapes with sprites alternates flushes at 4.3 µs each.

### The anti-aliasing is in pixels, not units

The shader divides the distance by the length of its own gradient, so the band is exactly one pixel wide whether a shape is drawn 1:1 under `ortho_2d()` or through a camera zoomed 50x either way. A tessellated circle would have to be rebuilt at every zoom to manage the same thing.

Two things about that were wrong before the GPU was asked, and both were found by rendering into a framebuffer and comparing the pixels against the field:

**`length(vec2(dFdx(d), dFdy(d)))`, not `fwidth(d)`.** `fwidth` is `|dFdx| + |dFdy|`, which is right only where an edge runs along an axis; on a 45° edge it overstates the slope by √2 and the band comes out 41% too soft. Measured, that was **0.13** of a pixel's coverage wrong around a circle's diagonals against **0.044** with the length.

**The gradient is measured before `abs()`, not after.** Taking it afterwards measures the crease that `abs()` folds into the middle of a stroke rather than the field's slope. Above about two pixels of stroke nothing shows, since the middle is saturated anyway — but on a hairline the crease *is* the stroke, and a one-pixel border came out as a ring of half-covered pixels, **0.35** wrong against 0.044. A 1px border is the most ordinary thing a UI draws.

With both right, every shape matches the field to **0.05 or better, identically at 0.25, 1 and 4 pixels per unit** — which is the resolution-independence claim, measured rather than asserted.

**The quad has to contain the band**, which is what `pixels_per_unit()` is for: zoomed out to a tenth, one pixel is ten units, and a margin of a fixed number of units would clip the edge exactly when aliasing is ugliest.

### The parts with no OpenGL in them

Tested with no window, and useful on their own.

| | |
|---|---|
| `rounded_box_distance(p, box, radius)` | Signed, negative inside. The shader computes the same six operations |
| `make_circle(centre, radius, style)` | What the call amounts to: a rounded box with no straight part |
| `make_rect(centre, size, style, corner_radius = 0, rotation = 0)` | **Clamps the radius** to half the smaller side, so too much rounding gives a capsule and, on a square, a circle. A negative size is a size |
| `make_line(from, to, thickness, style)` | Centre, half length and half thickness, plus the rotation carrying the direction. `from == to` gives a dot and a rotation of 0, not `atan2(0, 0)` |
| `pixels_per_unit(view_projection, viewport_width, viewport_height)` | The larger of the two axes; 1 at 1:1 under `ortho_2d()`. Never returns 0 |
| `shape_margin(stroke, pixels_per_unit)` | Half a stroke plus `shape_aa_pixels` worth of band |
| `sort_shapes_by_layer(shapes, scratch)` | Counting sort, stable within a layer, clamped outside the range |
| `write_shape_quad(shape, margin, out[4])` | The four corners, wound like a sprite's |
| `triangulate_polygon(points, out_indices)` | Ear clipping. Three indices per triangle, into `points` |
| `polygon_area2(points)` | Twice the signed area, positive counter-clockwise in a y-up frame |
| `struct ShapeVertex` | `position` `local` `box` `radius` `stroke` `colour` — 36 bytes |
| `struct QueuedShape` | The rounded-box fields, or `first_corner` + `triangles` for a polygon |

The three `make_*` functions do not police their arguments; the methods do. A circle of radius zero described by `make_circle` is a circle of radius zero, where `ShapeRenderer::circle()` declines to queue it — along with a rectangle with a zero side, a line with no thickness, and a polygon of fewer than three points.

**Position rotates; `local` does not.** The field is always evaluated in the shape's own upright frame, which is why rotation costs the shader nothing at all.

**The triangulator always terminates and never lies about how many triangles it made.** A self-intersecting outline has no ear-clipping answer, so rather than search forever it gives up and fans the rest from one corner — wrong-looking, bounded, and never a hang. A polygon of *n* points yields at most *n* − 2 triangles; fewer means points were collinear or repeated.

**The index buffer is rebuilt every frame**, unlike the sprite batcher's static one: a shape is four vertices or three times however many triangles a polygon needed, and the layer sort reorders them, so the pattern is different every frame.

**Two overlapping capsules at a polyline join blend twice** where they overlap — invisible at full alpha, a brighter dot below it.

Its shader is `assets/shaders/shape.vert` and `.frag`. Per-shape values arrive as vertex attributes, and the three that describe the shape are `flat`, so the fragment shader reads exactly the numbers that were written.

## `render2d/tilemap.h`

A grid of tiles in layers, culled to a view rectangle and drawn through the sprite batch.

| | |
|---|---|
| `empty_tile` | `-1`. **Any negative id draws nothing** |
| `max_tile_types` | 65536. A larger id carries no properties and is logged |
| `tile_coord_limit` | 2²⁴, the last integer a float can name. Coordinates clamp here |
| `struct TileCoord` | `x` `y`. May be outside the map — check `in_bounds()` |
| `struct TileRange` | `x0` `y0` `x1` `y1`, **half open**, plus `width()` `height()` `count()` `empty()` `contains(x, y)` |
| `struct TileInfo` | `frame` (which atlas cell the id draws as) · `group` · `solid` · `autotiled` · `autotile` |
| `struct TileLayer` | `name` `sort_layer` `tint` `visible` `tiles` — one full grid of ids, row-major |
| `tile_containing(origin, tile_size, world)` | Which cell a position is in. Floors, so it is right left of the origin |
| `tile_range(origin, tile_size, w, h, view_min, view_max)` | Which cells a rectangle touches, clamped to the map |
| `neighbour_nw` `neighbour_n` `neighbour_ne` `neighbour_w` `neighbour_e` `neighbour_sw` `neighbour_s` `neighbour_se` | 1, 2, 4, 8, 16, 32, 64, 128 |
| `enum class AutotileScheme` | `Edges` (four neighbours, 16 tiles) · `Corners` (eight, **47**) |
| `autotile_edge_tiles` · `autotile_corner_tiles` | 16 and 47 |
| `autotile_tile_count(scheme)` | How many tiles that scheme's sheet holds |
| `autotile_cull_corners(mask)` | Drops corners whose edges are not both there. **Idempotent** |
| `autotile_index(mask, scheme)` | Which tile of the sheet a neighbourhood draws |
| `autotile_mask_for(index, scheme)` | The inverse: what a tile index means. What a sheet is drawn against |
| `struct Autotile` | `first_frame` · `scheme` · `outside_matches` |

```cpp
d1::render2d::Tilemap map;
map.create(64, 48, { 32.0f, 32.0f });
const int ground = map.add_layer("ground", 0);
map.set_tile(ground, 3, 5, 12);
map.draw(batch, tileset, view_min, view_max);
batch.flush(d1::ortho_2d(width, height));
```

| | |
|---|---|
| `create(width, height, tile_size, origin = {0,0})` | Empty cells, no layers. A size that is not positive logs and makes no map |
| `ok()` · `width()` · `height()` · `tile_size()` · `origin()` · `set_origin(p)` | |
| `world_size()` | The far corner, for stopping a camera at the edge |
| `add_layer(name = "", sort_layer = 0)` | Appends a layer of empty cells, returns its index, or `-1` for a map with no size |
| `layer_count()` | |
| `set_layer_visible(l, on)` · `layer_visible(l)` | A hidden layer is not walked at all |
| `set_layer_tint(l, colour)` · `layer_tint(l)` | Multiplied into every tile of the layer |
| `set_layer_sort(l, n)` · `layer_sort(l)` · `layer_name(l)` | |
| `layer_tiles(l)` | The raw ids as a span, for saving. Empty for a bad index |
| `set_layer_tiles(l, span)` | Replaces a whole layer. **Refused whole** unless the span is exactly `width * height` |
| `in_bounds(x, y)` | |
| `tile(l, x, y)` · `set_tile(l, x, y, id)` | Off the map reads `empty_tile` and writes nothing |
| `fill(l, range, id)` | Clipped to the map |
| `clear_layer(l)` | Every cell back to `empty_tile` |
| `set_tile_frame(id, cell)` · `tile_frame(id)` | What an id draws as. **This is how a tile animates** |
| `set_tile_group(id, group)` · `tile_group(id)` | Which ids count as one terrain. An id is its own group by default |
| `set_autotile(id, rule)` · `clear_autotile(id)` · `autotile(id)` | Makes an id draw from its neighbours. Null when it does not |
| `neighbour_mask(l, x, y, outside_matches = true)` | Which neighbours share a cell's group |
| `tile_frame_at(l, x, y)` | **What one cell actually draws** — the per-cell answer `draw()` uses |
| `set_solid(id, on)` · `solid(id)` · `solid_at(l, x, y)` | Stored for Phase 5; nothing in the engine reads it |
| `tile_info(id)` · `tile_type_count()` | |
| `tile_corner(x, y)` · `tile_centre(x, y)` | The centre is what a sprite wants |
| `tile_at(world)` · `visible_range(view_min, view_max)` | |
| `draw(batch, atlas, view_min, view_max)` | Every visible tile of every visible layer. Returns how many |
| `draw_layer(batch, atlas, l, view_min, view_max)` | One layer, so two layers can use two tilesets |
| `last_drawn()` · `last_considered()` | Cells drawn against cells looked at |

### Culling is the whole feature

Tiles are on a lattice, so "which tiles does this rectangle touch" is four divisions rather than a search. Measured on this machine, one dense layer and a 1280×720 view at 32 pixels a tile:

| map | the whole map | culled | |
|---|---|---|---|
| 2048×2048 | 325.72 ms | 0.0137 ms | **23,800×** |
| 8192×8192 | 7273.47 ms | 0.0120 ms | **605,000×** |

A 2048-square map drawn without culling costs twenty frames to draw one. That is why `draw()` takes a view rectangle and there is no version of it that does not.

**`world/spatial.h` has nothing to offer here**, which is worth saying because it is the obvious thing to reach for. The hash grid is for objects at arbitrary positions, where finding the ones near a point genuinely is a search. Asking a second grid where the first grid's cells are would be slower than dividing by the tile size.

### The range is generous, not tight — and it has to be

An edge placed exactly on cell *k*'s boundary by a multiply divides back to something other than *k* **35% of the time**. Two routes through float do not agree on a boundary, so a range that is exactly right is not a property this can have, however it is spelled.

So `tile_range()` culls generously. Measured against a per-tile overlap test over 400,000 random cases, a quarter of them with an edge deliberately snapped onto a boundary:

- it is **never more than one cell larger per side** than the true range, and
- the most of a cell it ever leaves out is **1.4 × 10⁻⁵ of one** — four ten-thousandths of a pixel at 32 pixels a tile.

Those are not the same mistake. A cell left out is a hole in the map at the edge of the screen; a cell too many is one more sprite in a batch that was already cheap. The low edge floors and the high edge **ceils**, which is also exactly tight whenever the camera sits on a cell boundary — the common case, and the one a floor-and-add-one spelling would quietly cost a column and a row on, every frame.

A game whose tiles are *drawn* larger than their cell wants a margin and does not need one in the signature: pass a bigger rectangle.

### One flat vector per layer, and no chunks

Chunking was measured first, at four sizes, dense and sparse — the same way step 10b's benchmark cancelled the octree. One layer, a 40×23 tile view, microseconds per frame:

| map | dense flat | dense chunked | sparse flat | sparse chunked |
|---|---|---|---|---|
| 128² | 2.32 | 2.36 | 0.50 | 0.03 |
| 512² | 2.41 | 2.39 | 0.70 | 0.15 |
| 2048² | 3.91 | 2.86 | 2.10 | 0.16 |
| 8192² | 4.83 | 3.33 | 3.22 | 0.18 |

A frame at 60 Hz is 16,666 µs. The largest gap there is 3 µs — 0.02% of a frame — for an extra indirection on every tile lookup and a chunk allocator. Chunks also make *editing* slower: a million random `set_tile` calls cost 69 ms flat against 122 ms chunked.

Where chunks genuinely win is **memory on a large, mostly empty map**: at 8192² with one chunk in twenty used, 256.0 MB flat against 13.7 MB chunked. So the rule is flat up to a few thousand cells square, and chunks when a map is both huge and mostly empty. 2048² is 16 MB a layer and fine; 8192² is 256 MB and is not. The case for writing them has to beat those numbers.

### A tile id is not necessarily an atlas cell

`tile_frame()` maps one to the other, and it exists for animated tiles. Water is one id in the map and four cells in the sheet, and rewriting every water cell four times a second would be absurd — so the game drives an `Animator2D` and assigns its answer to the id:

```cpp
water.update(dt);
map.set_tile_frame(water_id, water.frame());   // every water cell, at once
```

That one line is also why this file includes nothing from `anim/`. `render2d` and `anim` are siblings in [rule 1](README.md#six-architectural-rules) and neither may include the other, so the tilemap holds a number and the game decides what puts it there.

### Solid tiles are stored and never queried

`set_solid()` records which ids are walls — per tile *type*, so one call marks every stone cell in the map, and the flag costs one byte per type rather than per cell. **Nothing in the engine reads it.** There is no collision until Phase 5, and inventing a query interface for a solver that does not exist would mean writing it twice. A cell off the map is not solid: "the edge of the map is a wall" and "the map continues past what is loaded" are both true of real games, so that one belongs to the game.

### Autotiling: 256 arrangements are 47 tiles

A cell can be drawn from *which of its neighbours match it* rather than from what was put there, so a line of dirt laid down with one id grows its own corners, ends and junctions. Two ids match when they share a `group`, and an id is its own group until `set_tile_group()` says otherwise — which is how three grass variants become one terrain a path can join across.

```cpp
map.set_autotile(path_id, { .first_frame = 16, .scheme = AutotileScheme::Edges });
map.set_tile(ground, x, y, path_id);          // one id, sixteen possible pictures
```

**`Edges` looks at four neighbours and needs no table at all** — the four bits *are* the index, 0..15. Enough for paths, platforms and pipes.

**`Corners` looks at all eight.** 256 arrangements collapse to **47** distinct tiles, because a corner cannot be seen unless both of its edges are filled: with N unset, whether NW is filled cannot change the picture, since the tile already has an open edge along the top. That one rule is the whole collapse, and 47 is derived rather than remembered — two independent ways, in the proof and again in the tests:

| edges present | combinations | live corners | tiles |
|---|---|---|---|
| none | 1 | 0 | 1 |
| one | 4 | 0 | 4 |
| two, adjacent | 4 | 1 | 8 |
| two, opposite | 2 | 0 | 2 |
| three | 4 | 2 | 16 |
| four | 1 | 4 | 16 |
| | | | **47** |

**The table is built at compile time from the culling rule**, so the two cannot disagree — and that turns out to be load-bearing in a way that was not planned. Breaking the rule so it yields more than 47 arrangements overflows the table's array *during constant evaluation*, and the build fails. Two mutations were caught that way rather than by a test: the compiler proves the count.

**The sheet has to be drawn against `autotile_mask_for()`.** The 47 are numbered by ascending mask, which is an arbitrary order, so that function is the inverse and is what a sheet generator, an editor or an artist's reference needs. `examples/15_tilemap` draws both of its autotile sheets from it in code, which means the pictures and the renderer are reading the same function and cannot disagree about what tile 33 means.

**`outside_matches` decides what the edge of the map is.** True — the default — makes a neighbour off the map count as the same terrain, so a cliff running off the edge keeps going instead of growing a border there. False draws the border, which is what a single-screen level wants.

**It is computed while drawing, not stored.** Baking the answer into a byte per cell was measured first:

| | |
|---|---|
| drawing, mask computed each frame | 12.10 µs |
| drawing, answer stored per cell | 4.79 µs |
| a million edits, plain | 34 ms |
| a million edits, keeping it true | 467 ms |

Storing it saves 7 µs on a 16,666 µs frame — 0.04% — and costs **14× the edit time**, four megabytes on a 2048² map, and an invalidation protocol that can be wrong. So the mask is built in the draw loop, where it cannot go stale.

`examples/15_tilemap` draws a 256² map — 196,608 cells across three layers — and looks at 2,952 of them to draw 1,276, **in one draw call**. `B` rebuilds it at 2048²: **12,582,912 cells**, sixty-four times as many, and the frame still looks at 2,829 to draw 1,033 in one call. That is the whole claim, measured in release.


**A layer sorts within one renderer and says nothing about another.** `ShapeRenderer` and `SpriteBatch` each sort their own queue, so what decides whether text lands on top of a panel is **which `flush()` ran last**, not which layer number was larger. The engine's own answer is *shapes first, then text* — [`ui/context.h`](#uicontexth) has done it that way since step 17, once per window layer. Step 20a's example was written the other way round and said so immediately: a heading came out nearly invisible under its own panel.

---

# anim

Things that happen over time. A sibling of `render2d/`, not a layer above it: nothing here draws, and nothing here knows what a texture is. Depends on `math/` only, so all of it tests with no window.

## `render2d/particles2d.h`

Fire, smoke, sparks, rain, dust and explosions. An emitter makes particles at a rate, moves them under gravity and drag, fades and grows and colours them over their lives, and queues each one as a [`Sprite`](#render2dsprite_batchh).

| | |
|---|---|
| `max_emitter_capacity` | 1048576 |
| `enum class EmitShape` | `Point` `Circle` `Ring` `Rect` `Line` |
| `struct Range` | `min` `max` · `pick(rng)` — equal ends draw nothing from the generator |
| `struct Particle` | `position` `velocity` `age` `lifetime` `rotation` `spin` `size` `tint` |
| `Particle::life_fraction()` | `age / lifetime`, saturated. A lifetime of zero answers 1 rather than dividing |
| `struct EmitterSettings` | Everything below, as public fields. Designated initializers must list them **in declaration order** — leaving one out is fine, putting one early is a compile error |
| — shape | `shape` `shape_size` `shape_angle` |
| — rate | `rate` (particles a second; fractions work) |
| — the draws | `lifetime` `speed` `size` `aspect` `spin` `start_rotation` `direction` `spread` `radial_velocity` `tint` |
| — forces | `gravity` `drag` |
| — over a life | `size_over_life` `colour_over_life` — [`Track`](#mathtrackh)s, read at `life_fraction()` |
| — drawn as | `texture` `uv_rect` `layer` `blend` |
| `struct EmitBatch` | `emitted` `dropped` |
| `emit_count(accumulator, rate, dt, room)` | Takes the whole particles out of the accumulator, leaves the fraction |
| `emit_fraction(before, rate, dt, index)` | Where inside the frame the `index`-th came due, 0..1 |
| `struct MotionStep` | `dt` `gravity` `drag` `terminal` `decay` — the part every particle shares |
| `motion_step(gravity, drag, dt)` | Works out `terminal` and `decay` once a frame |
| `advance_particle(particle, step)` | One step of motion. Exact, with drag or without |
| `spawn_particle(settings, rng)` | One particle, its `position` **relative to the emitter** |
| `particle_sprite(particle, settings)` | What it looks like now. An empty track leaves its property alone |
| `class ParticleEmitter` | |
| `create(settings, capacity = 1024, seed)` | Allocates once. Capacity is a hard ceiling, clamped to `max_emitter_capacity` |
| `settings()` | Mutable — a slider drives it, and a change affects particles born afterwards |
| `set_position(p)` · `position()` | The path since the last frame is what this frame's particles are spread along |
| `warp_to(p)` | Move without drawing a line from where it was |
| `set_emitting(on)` · `emitting()` | |
| `burst(count)` | Everything at once, wherever it is now. Works whether or not `emitting` |
| `update(dt)` · `draw(batch)` · `clear()` | |
| `alive()` `capacity()` `dropped()` `reset_counters()` | |
| `particles()` | What is actually alive, read-only |
| `blend()` · `reseed(seed)` | |
| `fire_settings()` `smoke_settings()` `spark_settings()` `explosion_settings()` `rain_settings(width)` | Ready-made, and ordinary `EmitterSettings` afterwards |

```cpp
d1::render2d::ParticleEmitter fire;
fire.create({ .rate = 110.0f, .lifetime = { 0.6f, 1.1f }, .speed = { 110.0f, 210.0f },
              .size = { 20.0f, 38.0f }, .direction = -d1::half_pi, .spread = 0.5f,
              .gravity = { 0.0f, -60.0f }, .drag = 1.5f,
              .size_over_life = d1::from_to_track(1.0f, 0.3f),
              .texture = &blob, .blend = d1::gfx::BlendMode::Additive }, 4000);

// ... each frame:
fire.set_position(torch);
fire.update(dt);
fire.draw(batch);
batch.flush(view_projection, fire.blend());
```

### The four things the measurements decided

**A rate is a carried accumulator, not a multiply.** `int(rate * dt)` emits *nothing at all* for any rate below the frame rate — 59 a second at 60 fps is `int(0.983)`, which is zero, forever — and is still 4% short at 1000/s.

**A particle is born where it came due, not where the frame ended.** On an emitter moving 300 px/s at 120 particles a second, every gap between neighbours should be 2.50 px; putting them all at the end of the frame makes them alternate 0 and 5. At 45 a second, where only some frames emit, they alternate 5 and 10 against an ideal 6.67 — a third of the spacing, jittering at frame rate. Placing each at the fraction of the frame it was actually due, and ageing it by the rest of that frame, makes every gap exact (standard deviation 0.00 at every rate tried).

**Drag is an exponential, worked out once per frame.** `v *= (1 - drag * dt)` is frame-rate dependent — 4.1% short at 30 fps against 0.5% at 240 — and *reverses* the velocity whenever `drag * dt > 1`, so an emitter that looks right at 60 fps throws its particles backwards at 30. The closed form of `dv/dt = g - k*v` is exact at every frame rate, measured against the analytic answer rather than against itself. Its exponential is free because drag and `dt` are the same for every particle in the emitter: 0.9982 ms against 0.9751 ms for 200,000 particles is the difference between calling `exp()` 200,000 times and calling it once.

**A particle lives in a flat vector and is removed by swapping** — and the number that looked like a reason not to was measuring the wrong thing. Swap-removal leaves **49% of neighbours out of birth order**, which sounds alarming for alpha blending; but a *static* wrong order is invisible, since nobody knows which spark should have been on top. What would be visible is order that changes between frames, and that is **0.06% of pairs per frame** (worst 0.45%). Against that, keeping birth order exactly costs +130% and a pool with a free list costs +140% for stable indices nothing wants. Additive blending is commutative, so for the glowing half of the effects order cannot matter at all.

### What it costs

546 million particle-updates a second in release on this machine, so **100,000 particles are 0.18 ms** — 1.1% of a 60 fps frame. Building their sprites is the larger half at 0.88 ms. `examples/16_particles` runs six emitters at **815 particles in 0.307 ms and four draw calls**. A CPU emitter feeding `SpriteBatch` is nowhere near embarrassing, so the compute-shader version the stack leaves room for has no case yet — the same rule as [the octree](#worldspatialh) and the mapped vertex ring: the number to beat is written down.

### Blend mode is declared here and applied by the caller

`SpriteBatch` takes a blend mode per *flush*, so an emitter carries `blend` as a field and whoever draws groups by it: queue every alpha emitter, flush, queue every additive one, flush again. Two flushes however many emitters there are. Hiding it inside `draw()` would hide it from the only place that can do anything about it.

### The shapes, and the one that has a right answer

`Circle` samples `radius * sqrt(u)`, not `u * radius`. The naive form puts **2.2× too many points in the middle fifth and 0.52× too few at the rim**, which reads as a bright core nobody asked for. `radial_velocity` aims each particle away from the emitter's centre instead of along `direction`, which is what makes `Circle` and `Ring` worth having; at the exact centre there is no outward, so it falls back to `direction` rather than to `atan2(0, 0)`.

### Capacity, and what a hitch does

Capacity is fixed at `create()` and never grows: particles that come due when the emitter is full are dropped and counted in `dropped()`. A steady state needs about `rate * lifetime.max`. The accumulator keeps only the *fraction* — whole particles that did not fit are dropped rather than carried, because a 250 ms hitch at 2000/s is 500 particles at one instant and paying the backlog into the next frame turns one lump into two.

**An infinite or enormous rate is bounded before the fraction is taken off it.** `inf - inf` is a NaN, and a NaN accumulator emits nothing ever again. That was a real bug, found by a test written to close a mutation escape rather than by the example or the sanitizers.

### The presets assume `ortho_2d()`

Which means **y points down**: "up" is a negative `direction`, and rain falls toward +y. Through a y-up camera, negate `direction` and `gravity.y`.

## `anim/tween.h`

One value moving from one thing to another along an easing curve. Header-only.

| | |
|---|---|
| `enum class Loop` | `Once` `Repeat` `PingPong` |
| `struct Tween<T>` | `from` `to` `duration` `delay` `curve` `loop` `elapsed` — all public |
| `Tween::update(dt)` | Advances the clock. A negative step is clamped away, not rewound |
| `Tween::value()` | `lerp(from, to, eased())` |
| `Tween::progress()` · `eased()` | 0..1 before and after the curve |
| `Tween::done()` · `restart()` · `finish()` | `finish()` clears the delay as well as the duration |
| `tween_progress(elapsed, duration, delay, loop)` | The whole of the timing, as a free function |
| `tween_done(elapsed, duration, delay, loop)` | |

```cpp
d1::anim::Tween<d1::Vec2> slide{ .from = { -300.0f, 40.0f }, .to = { 24.0f, 40.0f },
                                 .duration = 0.45f, .curve = d1::Easing::OutBack };
// ... each frame:
slide.update(dt);
panel_position = slide.value();
```

**A tween holds its value; it does not write to yours.** A `float*` the tween assigns to dangles the first time a component is swap-removed from a `ComponentStore` or a `std::vector` reallocates — routine in this engine rather than exotic. The cost is one visible assignment per frame at each call site; the gain is that nothing has to outlive anything, and the whole class tests with no scene and no allocation.

**The fields are public, and `elapsed` is one of them.** Assigning it seeks; `restart()` is only a name for setting it to zero. The same reasoning that makes `Sprite` and `ShapeStyle` plain structs.

**The default curve is `OutCubic`, not `Linear`**, because almost everything a player sees should arrive gently, and a default that looks cheap is a default nobody benefits from.

**`PingPong`'s round trip is two durations**, not one — a 1-second ping-pong is a second out and a second back. **`Repeat` wraps to 0, not to 1**: for something that repeats, the end and the beginning are the same place, and returning 1 would hold the final value for two frames every lap.

**A duration of zero arrives immediately** rather than dividing by zero, including at `elapsed == 0`. That last part is not decoration: checking the clock first and the duration second — which reads perfectly well — makes an instant tween report `done()` while `progress()` is still 0, so a value driven by it sits on `from` for ever.

**Not for rotations.** `Tween<Quat>` compiles and is wrong: lerping quaternions gives neither constant angular velocity nor a normalized result. Tween the angle, or call [`slerp()`](#mathquath).

## `anim/timeline.h`

Several things on one clock: one after another, at the same time, after a wait, or at a single moment.

| | |
|---|---|
| `Timeline::add(start, duration, curve, apply)` | A track at an absolute time |
| `Timeline::append(duration, curve, apply)` | The same, starting where everything so far ends |
| `Timeline::wait(seconds)` | Moves only where the next `append` lands. Stores no track |
| `Timeline::at(when, fire)` · `then(fire)` | One thing, at one moment |
| `Timeline::update(dt)` | A negative step does not rewind |
| `Timeline::restart()` · `finish()` · `clear()` | |
| `Timeline::time()` · `duration()` · `done()` | |
| `Timeline::track_count()` · `callback_count()` | |
| `using TrackApply = std::function<void(float)>` | Takes eased 0..1 |
| `using TrackFire = std::function<void()>` | |

```cpp
d1::anim::Timeline intro;
intro.append(0.45f, d1::Easing::OutBack, [&](float t) { panel_x = d1::lerp(-340.0f, 0.0f, t); });
intro.then([&] { play(thud); });
intro.append(0.30f, d1::Easing::OutCubic, [&](float t) { title_alpha = t; });
// ... each frame:
intro.update(dt);
```

**A track is a span and a function, not a tween.** `Tween<T>` is a template, so a container of them would be a container of one type; handing the eased progress to a lambda costs an indirection and takes any type at all.

### The three rules about when a track is applied

Each of them is a decision, and each is invisible in a screenshot — a value left half-animated looks like a bug somewhere else entirely.

1. **Nothing before it starts.** A track that has not begun does not apply its 0, or two sequential tracks on one value would fight: the second would pin the value to its own start while the first was still moving it.
2. **Exactly once at 1.** When a track ends it applies its final value and stops applying anything, so it cannot clobber whatever runs next. Exactly 1, not nearly 1 — a panel that stops two pixels short is the classic symptom of a track that stops one frame early.
3. **A skipped track still lands.** One enormous `dt` — a breakpoint, a loading hitch, a dragged window — must not leave a value half animated for ever, so a track jumped clean over is applied at 1 on the way past.

**Callbacks fire once, earliest first.** They are kept sorted by when they happen rather than by when they were added, because a big `dt` fires several at once and "the order they were added" means nothing to a player. Two at the same moment keep the order they were given.

**`finish()` fires the callbacks that had not fired yet**, as well as landing every track. That is what a "skip the cutscene" button needs: moving only the clock would leave half the state the cutscene was setting up unset.

**A null `apply` or `fire` is refused rather than stored.** Calling a default-constructed `std::function` throws, and with exceptions off that is `std::abort` at some unrelated moment later.

## `anim/animator2d.h`

Elapsed time to which frame of a sprite sheet to draw, and what to fire when it gets there.

| | |
|---|---|
| `struct Clip` | `first_frame` `frame_count` `fps` `loop` |
| `Animator2D::add_clip(name, clip)` | A name that exists is **replaced**, not added again |
| `Animator2D::play(name)` | False if the name is unknown. Playing what is already playing does **not** restart it |
| `Animator2D::restart()` · `set_paused(bool)` · `paused()` | |
| `Animator2D::on_frame(clip_name, frame, event)` | Fires on arriving at a clip-local frame, once per pass |
| `Animator2D::update(dt)` | |
| `Animator2D::frame()` | The **sheet** index: `first_frame` + `local_frame()` |
| `Animator2D::local_frame()` · `finished()` · `playing()` · `elapsed()` | |
| `Animator2D::current_clip()` · `clip(name)` · `clip_count()` | |
| `clip_frame(clip, elapsed)` | Clip-local, as a free function |
| `clip_duration(clip)` · `clip_period(clip)` · `clip_finished(clip, elapsed)` | |

```cpp
d1::anim::Animator2D animator;
animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
animator.add_clip("hit",  { .first_frame = 6, .frame_count = 3, .fps = 18.0f,
                            .loop = d1::anim::Loop::Once });
animator.on_frame("walk", 2, [&] { play(footstep); });
animator.play("walk");
// ... each frame:
animator.update(dt);
batch.draw({ .texture = atlas.texture(), .uv_rect = atlas.uv(animator.frame()) });
```

**There is no rendering in it**, which is why it is in `anim/` rather than beside `SpriteBatch`. It answers with an index; what that indexes is the caller's business. Putting it in `render2d/` would have made two siblings depend on each other for the sake of one enum.

**Clips are named, frames are numbered.** `play("walk")` rather than `play(0, 6, 12.0f)`, which spreads the same three magic numbers over every call site. Naming individual frames would mean teaching `TextureAtlas` about names, and that belongs with the asset registry at step 19.

**Playing the clip that is already playing does not restart it.** A state machine calls `play("walk")` every frame; restarting here would pin the animation to frame 0 for ever and look like the animator was broken rather than the call site.

### The seams, which is where all of this actually lives

**Every frame of a loop gets one whole interval, including the last.** Wrapping on `frame_count - 1` gives the last frame half the screen time of the others — a stutter once a second that is invisible in a still.

**A ping-pong round trip is `2 * frame_count - 2` frames, not `2 * frame_count`.** Counting twice the frames holds both ends for two ticks and puts a visible hitch at each turn.

**An event on frame 0 fires.** It does not, if the clock starts by claiming frame 0 has already been visited — and frame 0 is exactly where "spawn the hitbox" tends to live.

**A `dt` that skips frames still fires the events in between, in order** — a loading hitch must not swallow a footstep. **But a `dt` longer than the whole loop fires each event once, not once per lap**: three laps arriving at once should leave the game having taken one footstep, not six, and if events spawn anything then six is a bug with consequences.

**Events belong to the clip, not to the animator**, so "footstep on frame 2" survives switching away and back, and never fires for whatever happens to be on frame 2 of something else.

**The clock is wrapped by the clip's period every update.** Left to climb, `elapsed` reaches a size where float cannot resolve a frame boundary and a looping animation starts stuttering for no visible reason.

**A frame rate of zero holds the first frame** rather than dividing by it, because a paused animation is a reasonable thing to ask for from a data file and a crash is not.

### What accumulated float time cannot promise

An animation reaches the same frame at 30, 60 and 240 fps — *except* exactly on a frame boundary. Adding `dt` drifts a few ulp either way, so at exactly one whole frame one rate lands at 0.9999994 and shows the previous frame while another lands at 1.0000001 and shows the next. That is a property of adding floats and no care inside the animator fixes it. It is worth knowing before writing a test, or a game, that asks which frame is showing at exactly *t*.

---

---
# audio

Everything between a file of samples and a speaker. Four files: one reads WAV,
one holds a short sound in memory, one streams a long one off the disk, and one
mixes whatever is playing into the block the sound card asked for.

**None of it knows what a thread is.** The mixer is an ordinary object whose
`render()` you can call in a test and then look at every number that came out.
The thread, the sound card and every atomic live one level down in
[`platform/audio_device.h`](#platformaudio_deviceh), which is what a game
actually calls.

## `audio/wav.h`

Reads a WAV header and turns its raw sample bytes into interleaved float.

| | |
|---|---|
| `enum class WavFormat` | `PcmU8` `PcmS16` `PcmS24` `PcmS32` `Float32` |
| `struct WavInfo` | `format` `channels` `sample_rate` `frame_count` `data_offset` `data_bytes` |
| `WavInfo::bytes_per_sample()` · `bytes_per_frame()` · `duration_seconds()` | |
| `wav_parse(bytes)` | `optional<WavInfo>`. Validates as far as the start of the samples |
| `wav_sample_bytes(info, bytes)` | The sample region, **clamped to what is really there** |
| `wav_frames_in(info, byte_count)` | Whole frames only |
| `wav_decode(info, src, frames, dst)` | Frames written, which is fewer if `src` is short |

```cpp
const auto bytes = d1::read_binary_file(d1::asset_path("audio/blip.wav"));
const auto info  = d1::audio::wav_parse(*bytes);
std::vector<float> samples(info->frame_count * info->channels);
d1::audio::wav_decode(*info, d1::audio::wav_sample_bytes(*info, *bytes),
                      info->frame_count, samples.data());
```

**This is the one file format the engine decodes itself, and that is not an exception to the dependency policy.** A WAV is not a codec: it is a tag, a chunk table and then the samples, uncompressed, exactly as they will be played. There is nothing to decode. Writing it costs about a hundred lines and buys two things — `audio/` needs no dependency to make a sound, and the *streaming* case falls out for free, because "where do the samples start and how wide is one" is the only question a music stream ever asks. OGG (`stb_vorbis`) and MP3 (`dr_mp3`) are real decoders, were planned for later, and arrive with `assets/` at step 19 — behind `Sound` and `MusicStream`, so nothing above changes.

**Compressed formats are refused by name rather than misread as PCM.** A-law, mu-law, ADPCM, GSM and MP3-in-a-WAV all get a log line saying what they are. This matters more than it looks: an ADPCM file read as if it were PCM is a burst of noise at full scale, which is the worst thing a sound engine can do to somebody wearing headphones.

**`wav_parse` does not need the samples to be present.** Hand it the first four kilobytes of a file and it will find the format and say where the data begins, which is what lets [`MusicStream`](#audiomusich) open a four-minute track without reading a four-minute track.

**A data chunk that claims more than the file holds is clamped, not believed.** `frame_count` is what is really there; `data_bytes` keeps the header's claim so the two can be compared. A file cut short mid-download plays the part that arrived.

**`WAVE_FORMAT_EXTENSIBLE` is unwrapped.** Modern tools write it for anything above two channels, and it hides the real format code in the first two bytes of a GUID at the end of the `fmt` chunk. Treating it as unsupported would reject ordinary files.

**Chunks are padded to an even length and the pad is not counted in the size.** Forgetting that puts the walk one byte into the next tag, where nothing matches, and a perfectly good file is reported as having no data chunk.

**24-bit is the one that needs care.** There is no 24-bit integer type, so the three bytes are assembled into the *top* of a 32-bit one and shifted down, which is what sign-extends them. Building them in the low bits instead makes every negative sample a large positive one — violent distortion, and invisible to a test that only uses positive values.

## `audio/sound.h`

A short sound, decoded, in memory, as interleaved float.

| | |
|---|---|
| `Sound::from_samples(interleaved, channels, rate)` | Takes ownership. A trailing partial frame is dropped |
| `Sound::from_wav_file(path)` · `from_wav_memory(bytes)` | `optional<Sound>`; logs why on failure |
| `empty()` · `channels()` · `sample_rate()` · `frame_count()` · `duration_seconds()` | |
| `samples()` | `span<const float>`; frame *f* channel *c* is `[f * channels() + c]` |
| `peak()` | Largest absolute sample |
| `resampled_to(rate)` | A copy at another rate, or itself when it already matches |

```cpp
auto blip = d1::audio::Sound::from_wav_file(d1::asset_path("audio/blip.wav"));
if (blip) device.play(*blip, { .volume = 0.6f });
```

**A `Sound` must outlive every voice playing it.** The mixer keeps a plain pointer — no reference counting, because counting references on the audio thread is exactly the bookkeeping that would have to be lock-free to be safe there. [`AudioDevice::stop_sound()`](#platformaudio_deviceh) takes a sound out of the mixer and *waits* for the audio thread to confirm, so a level teardown needs no rule about ordering.

**Float rather than the 16-bit integers the file almost certainly holds**, because the mixer sums voices and then scales them, and doing that in integers means deciding where the headroom goes at every step. Four bytes a sample costs 8 MB for three minutes of stereo, which is a non-issue for the short sounds this type is for — and is the whole reason the long ones stream instead.

**Generated and loaded sounds are the same thing.** `from_samples` takes a vector of floats, so every sound effect in `18_audio` is arithmetic rather than an asset, and a test can build one without touching a disk.

**`resampled_to` is linear**, and a game normally gets rate conversion from [`AudioDevice::load_wav()`](#platformaudio_deviceh) instead, which uses SDL's better resampler. This one exists for sounds built in code and as the fallback when SDL's conversion fails.

## `audio/mixer.h`

Everything currently making a sound, turned into one block of interleaved stereo float. No threads, no locks, no SDL.

| | |
|---|---|
| `using VoiceId` | `uint64_t`; 0 is "no voice", ids are never reused |
| `enum class Bus` | `Master` `Music` `Sfx` `Ui` `Count` · `bus_count` |
| `enum class PanLaw` | `Linear` `EqualPower` `Compromise` (the default) |
| `enum class Attenuation` | `None` `Inverse` (default) `Linear` |
| `struct Listener` | `position` `forward` `up` `velocity` |
| `struct PlayDesc` | `volume` `pitch` `loop` `bus` `pan` · `positional` `position` `velocity` `attenuation` `min_distance` `max_distance` `rolloff` |
| `struct MixStats` | `active_voices` `frames_mixed` `peak` `clipped_samples` |
| `Mixer(sample_rate, max_voices = 64)` | |
| `play(id, sound, desc)` | False if every voice is busy or the sound is empty |
| `stop(id)` | Ramps to zero across one block, then frees — this is what stops a click |
| `stop_now(id)` · `stop_all()` · `stop_sound(sound)` | Immediate |
| `set_volume` `set_pitch` `set_pan` `set_position` `set_velocity` `set_looping` `set_paused` | All take a `VoiceId`, all return false for a stale one |
| `is_playing(id)` · `active_voices()` · `playback_position(id)` · `voice_id_at(index)` | |
| `set_bus_volume(bus, v)` · `bus_volume(bus)` | |
| `set_listener()` · `listener()` · `set_pan_law()` · `set_doppler_factor()` | |
| `set_music(stream, fade_seconds)` · `music()` · `music_is_crossfading()` · `music_gain()` · `outgoing_music_gain()` · `music_slot(i)` | |
| `prepare(max_frames)` | Sizes the internal scratch so `render()` never allocates. Call it before the device starts |
| `render(out, frames)` | Interleaved stereo, **overwrites** rather than adds |
| `stats()` · `take_clipped_samples()` | |
| `attenuation_for(model, distance, min, max, rolloff)` | Free function |
| `pan_gains(law, pan, &left, &right)` | Free function |
| `pan_for_position(listener, source)` | Free function; -1 is fully to the listener's left |
| `doppler_ratio(listener, position, velocity, factor)` | Free function; 1.0 when `factor` is 0 |

```cpp
d1::audio::Mixer mixer(48000);
mixer.play(1, footstep, { .positional = true, .position = where });
std::vector<float> block(512 * 2);
mixer.render(block.data(), 512);      // and now every sample can be checked
```

### The four rules are free functions, on purpose

`attenuation_for`, `pan_gains`, `pan_for_position` and `doppler_ratio` could all have been lines inside the mixing loop. They are not, for the reason step 17 learned twice: **a rule that cannot be called is a rule no test can disagree with.** `Context::rect_of()` and `SpriteBatch::queued_sprites()` were both added for that reason and both immediately caught something. `pan_gains` did too — see below.

### The pan law had two right answers and neither was the obvious one

Panning by `1-t` and `t` keeps the *sum* constant, and its **power is 3.01 dB down in the middle** — a sound sweeping across the screen dips as it passes the centre. The textbook fix is `cos`/`sin`, measured at **0.00e+00 dB** of variation, because it is an identity rather than an approximation.

But that is only true for two speakers heard apart. Summed into one — which is what a mono device does, and **SDL reports this machine's default playback device as one channel** — the two feeds are the same signal, so they add as amplitudes and equal-power panning is **+3.01 dB** in the middle instead. Each law is perfect in one world and 3 dB wrong in the other.

The geometric mean of the two is **1.51 dB out in both**, so that is the default. All three are here, because a game that knows what it is being played on can have the exact one.

| law | stereo | summed to mono |
|---|---|---|
| `Linear` | 3.01 dB dip | exact |
| `EqualPower` | exact | 3.01 dB lift |
| `Compromise` | 1.51 dB | 1.51 dB |

**`pan_gains` clamps its two curves, and that is a bug fix rather than tidiness.** π/2 rounded to a float is 4.37e-08 *larger* than the real thing, so `cos(1.0f * half_pi)` is **-4.37e-08** — a negative gain, which is a channel played back with its phase inverted. Inaudible at that size and wrong at any size, and one rounding away from worse: the compromise law takes a square root of a product of those curves, and a negative there is a NaN. A test asking for the range of every law over the whole sweep is what found it.

### A gain that changes between blocks is a click, and the ramp is not optional

A 220 Hz sine at 48 kHz steps at most **0.0288** between neighbouring samples. Cutting its gain from 1 to 0 at a block boundary makes one step of **0.99995** — **35x** the largest step the waveform itself ever takes, which is an edge, and an edge is a click across the whole spectrum. Spreading the same change across one 512-frame block brings the worst step to **1.00x** natural.

So every gain here is a pair — where it is, and where it is going — interpolated per sample. Three things follow:

- **`stop()` does not stop.** It asks for a gain of zero and the voice ends one block later, 10.7 ms at 48 kHz. `stop_now()` is the one that clicks.
- **`play()` does not fade in.** A voice starts *at* its target gain. The ramp exists to stop a change clicking; ramping the start would soften every attack, and an attack is most of what a game sound effect is.
- **Pausing fades out and then holds its place.** A paused voice that has reached silence produces nothing and keeps its cursor, so resuming carries on from where it was — at the cost of the ~10 ms it spent fading.

### Linear interpolation, and the cheaper case is the common one

A voice reads its source at a fractional step, which is how both "44.1 kHz file on a 48 kHz device" and "play this a fifth higher" are spelled. Catmull-Rom is the better interpolator and was measured rather than assumed:

| | ns per sample | voices at 1% of a frame |
|---|---|---|
| straight copy (step exactly 1) | 1.34 | 78 |
| linear | 2.09 | 50 |
| Catmull-Rom | 4.50 | 23 |

It also **overshoots**: reading a full-scale square wave back at **+1.20 dB**, because four-point splines are not blends of their neighbours and can leave their range. Linear cannot — it is always between the two samples it sits between.

What linear costs is a top-octave roll-off (-0.95 dB at 8 kHz, -3.94 dB at 16 kHz) and an alias floor that rises from **-62 dB at 1 kHz to -26 dB at 8 kHz**. And the case that suffers most — a file whose rate is not the device's — is one [`AudioDevice::load_wav()`](#platformaudio_deviceh) converts away at load, after which the step is exactly 1.0 and nothing is interpolated at all unless a game asks for a pitch change.

### The cursor is a double, and that is not a free choice

A voice's position is in source frames and advances by a fraction for ever. Driven for one hour of a 1.3 s loop at 44.1 kHz on a 48 kHz device:

| | position after an hour | error |
|---|---|---|
| exact (one multiply) | 13230.000000 | — |
| `float` cursor | 38251.187500 | **25,021 frames** |
| `double` cursor | 13229.999835 | 0.000165 frames |
| `int64` frame + `double` fraction | 13230.000000 | 0 |

The float does not merely drift, it **stops being able to advance**: near ten million its smallest step is a whole frame. The double is 3.4 nanoseconds out after an hour, so that is what a voice keeps. The exact split is written down in case a reason to want it ever appears.

**A looping voice interpolates across its own seam.** At the last frame the second sample wraps to frame 0, so the join is continuous; a non-looping one holds instead.

### Positional voices

`Listener` uses the engine's convention — -Z forward, +Y up — so `right` is `forward × up`. A 2D game sets the position from the camera, leaves the orientation alone, and puts sources at `z = 0`; the maths then reduces to panning by how far left or right of centre a thing is.

**Distance halves the gain at every doubling** under `Inverse`, which is what sound does. Note the trap it comes with: **`max_distance` is where the attenuation stops changing, not where the sound stops.** At the defaults a source 10 km away is still playing at -54 dB. `Linear` is the model that reaches real silence.

**Inside `min_distance` the pan collapses toward the centre.** Without it, a source passing through the listener's own position flips from hard left to hard right between two frames — direction is all panning looks at, and direction reverses instantly there.

**A positional stereo source is summed to mono before it is placed.** A sound coming from somewhere has one place to come from.

**A non-positional stereo source is *balanced*, not panned**: `pan` turns one side down and leaves the middle at full scale, because a stereo recording is already placed and a pan law would make it quieter for no reason.

**Doppler is off by default**, and the numbers say why: at 3 m/s — a 2D game moving 300 px/s at 100 px to the metre — the shift is **15.2 cents**, against a just-noticeable difference of 5–10 cents on a held tone and more like 20–30 on a short effect. `doppler_factor` scales it, so a game that wants the effect can exaggerate it. A source moving faster than sound is clamped rather than allowed to produce a negative playback step.

### Headroom

Voices sum, and eight full-scale sounds with unrelated frequencies peak at **7.49**, not at 1.0 — peak grows with the number of voices while loudness grows with its square root. The mixer clamps at the end and counts what it clamped, so `take_clipped_samples()` can say "turn something down" rather than leaving a game to wonder why loud passages buzz. `stats().peak` is measured *before* the clamp, so it reports the truth.

**A single NaN is replaced with silence rather than passed on.** One would otherwise survive every later multiply and reach the sound card.

## `audio/music.h`

A long piece of audio, played off the disk a little at a time.

| | |
|---|---|
| `open(path, output_rate, loop = true, buffer_seconds = 0.5f)` | Delivers stereo at `output_rate` |
| `close()` · `is_open()` | |
| `pump()` | **Game thread.** Tops the ring up; returns frames added |
| `read(out, frames)` | **Audio thread.** Copies out; short reads are filled with silence |
| `restart()` · `set_looping()` · `looping()` | |
| `duration_seconds()` · `position_seconds()` | Position is where the *decoder* has reached |
| `buffered_frames()` · `buffer_capacity_frames()` | |
| `underruns()` · `clear_underruns()` · `finished()` | |

```cpp
d1::audio::MusicStream track;
track.open(d1::asset_path("audio/theme.wav"), device.sample_rate());
device.play_music(track, 2.0f);        // two-second crossfade
while (running) device.update();       // this is what pumps it
```

**Where the work happens is the whole design.** Reading a file means asking the operating system for something, which can take any amount of time it likes, and the audio thread is the one thread that cannot wait. So the file is never touched from there: `pump()` reads, decodes, resamples and converts to stereo on the **game thread**, and `read()` copies out of a ring on the audio thread and does nothing else.

**That makes the buffer the thing that has to be right, and it was sized against a number.** The game thread not running is exactly what a frame hitch is, so the ring has to hold more audio than the longest stall you intend to survive. Stereo float at 48 kHz is 375 KB a second; the default half second is **187 KB**, and `18_audio` has a `hitch` command that demonstrates the edge:

| stall | buffer left afterwards | underruns |
|---|---|---|
| 200 ms | 23,551 of 32,767 frames | 0 |
| 600 ms | 6,143 | 0 |
| 900 ms | 0 | 15 |
| 2000 ms | 0 | 109 |

It recovers on the next `pump()` in every case. `underruns()` is therefore a number a game can check rather than guess at — and running dry at the natural end of a track is not counted, because that is the end of the track rather than a fault.

**A stream nobody pumps goes silent**, which is the same contract as every other `update()` in the engine.

**Rate conversion happens on the way in**, so a 16 kHz file on a 44.1 kHz device costs the game thread a resample once and the audio thread nothing. `18_audio`'s two music loops are 16 kHz for exactly that reason.

**A loop is seamless because `restart()` leaves the decoded tail alone.** What is already in flight belongs to the end of the track and is heard before the beginning arrives.

**Crossfading holds two streams**, and starting a third change while one is running drops the older outgoing track — two slots hold two tracks, and there is nowhere to put a third.

---

# assets

Loading things from disk, and owning them once they are loaded. Sits above `render2d/`, `audio/` and `anim/` in the dependency chain rather than beside them, because a registry of sounds has to call into `audio/` and a registry of fonts has to call into `render2d/`.

## `assets/image.h`

Pixels on the CPU: a width, a height, and one byte per channel, tightly packed. PNG, JPEG and BMP, decoded by [stb_image](third_party/stb/stb_image.h). No OpenGL in it, so all of it tests with no window.

| | |
|---|---|
| `Image::from_file(path, channels = 4)` | Reads through `core/file.h` and decodes. Nothing, and a logged reason, on failure |
| `Image::from_memory(bytes, channels = 4)` | The same from bytes already in hand |
| `Image::from_pixels(pixels, w, h, channels)` | Pixels built rather than decoded. Rejects a buffer that is not `w * h * channels` |
| `Image::width()` · `height()` · `channels()` | What came out |
| `Image::source_channels()` | What the **file** held, before conversion. Zero for a built image |
| `Image::pixels()` | The whole buffer, row-major, **top row first** |
| `Image::pixel(x, y)` | The first byte of one pixel, or `nullptr` outside |
| `Image::empty()` · `byte_size()` | |

```cpp
std::optional<d1::assets::Image> img =
    d1::assets::Image::from_file(d1::asset_path("textures/hero.png"));
if (img) upload(img->width(), img->height(), img->pixels().data());
```

**The top row comes out first, and nothing is flipped.** The instinct is that OpenGL's bottom-left texture origin needs an image turned over on the way in; it does not, here. [`render2d/texture_atlas.h`](#render2dtexture_atlash) committed 2D to v increasing downward, paired with `ortho_2d()`'s downward y, so a sheet arrives the right way up with no flip anywhere. Flipping here would stand every sprite in the engine on its head.

**Asking for fewer channels converts rather than selects.** A colour image asked for one channel gives *brightness*, so pure red arrives as 76 rather than 255. Right for making something grey, wrong for reading a mask packed into the red channel.

**Sixteen bits a channel are truncated to eight, silently** — 65535 becomes 255. An image authored at 16 bits for a height field arrives as a staircase and nothing says so.

**A corrupt file is not always refused.** stb_image does not verify PNG checksums, so a flipped byte can decode into wrong pixels rather than an error.

Three formats are compiled in and six are not — GIF, PSD, PIC, PNM, TGA and HDR are switched off in `third_party/stb/stb_image.cpp`, which cuts 148 KB of object code to 94 KB and leaves out most of the library's history of security fixes. HDR is the one to expect back, at Phase 6.

---

## `assets/registry.h`

Loads a thing once, hands out a handle, counts who is holding it, and rebuilds it when the file changes. A class template, so it works for any type — [`library.h`](#assetslibraryh) has one per asset type already wired up.

| | |
|---|---|
| `Asset<T>` | A handle with a type on it. `valid()`, comparable |
| `AssetInfo` | `key`, `refs`, `revision`, `watched` |
| `Registry<T>(load, retire = {})` | `load` builds from a path and appends the files it read; `retire` runs on a value about to stop being the live one |
| `Registry::set_loader()` · `set_retire()` · `has_loader()` | |
| `Registry::set_poll_interval(seconds)` | How often a watched file's timestamp is read. Default 0.25; **zero** checks every call, which is what a test wants |
| `Registry::load(key)` | The one to call. Already loaded means the same handle and one more holder |
| `Registry::insert(key, value)` | An asset built rather than loaded. Nothing watched; an existing key is replaced in place |
| `Registry::find(key)` · `contains(key)` | Look without taking hold |
| `Registry::retain(a)` · `release(a)` | One more holder, one fewer. At zero it is retired and freed |
| `Registry::get(a)` | The value, or `nullptr` for a handle it no longer has |
| `Registry::info(a)` · `revision(a)` · `ref_count(a)` | |
| `Registry::reload_changed()` | Once a frame. Returns how many were rebuilt |
| `Registry::reload(a)` | Rebuild whether or not anything changed |
| `Registry::for_each(fn)` · `size()` · `empty()` · `clear()` | |

```cpp
d1::assets::Registry<Image> images(
    [](const std::filesystem::path& file, std::vector<std::filesystem::path>& reads) {
        reads.push_back(file);
        return Image::from_file(file);
    });

d1::assets::Asset<Image> hero = images.load("textures/hero.png");
images.reload_changed();                       // once a frame
if (const Image* img = images.get(hero)) { /* ... */ }
images.release(hero);
```

**A reload keeps the handle**, and that is the decision the rest of the design hangs off. Hot reload exists so that saving a file changes what is on screen without anything else being told, so the generation does *not* move. Instead: **the generation answers "is it gone"** — it moves on release, and a stale handle reports nothing rather than reading freed memory — and **the revision answers "has it changed"**, counting up on every successful reload, for the few holders that cached something derived from the contents. `TextureAtlas` is the real case: it is built from a width and a height, so a texture that reloads at a different size leaves every uv it computed wrong.

**A reload that fails changes nothing.** The old value stays and a warning is logged, because an editor saving a file *is* a half-written file on disk for a millisecond or two, and the watch can fire in exactly that window.

**An asset is watched by the files it actually read.** The load function is handed a list to append to: an image appends one, a shader appends its `.vert` and its `.frag`, a glTF model will append itself and its textures. That is the rule that dissolved the expected special case — what makes a shader different is not the recompile, it is the second file. A loader that appends nothing gets its own key watched.

**Every watch is polled before anything is rebuilt.** Stopping at the first one that fired would leave the other files' timestamps unread, and each would report the same save again on the next poll.

**`load()` is a load-time call.** A key that fails to load is not remembered, so calling it every frame for a file that is not there reads the disk every frame. Load once, keep the handle: a lookup by handle is **1.9 ns** against **28.6 ns** by path string.

**The retire function is not a tidiness hook.** [`audio::Sound`](#audiosoundh) must outlive every voice playing it, so replacing one under a playing voice is a read of freed memory on the audio thread. That is where `AudioDevice::stop_sound()` goes.

Built on [`core/slot_map.h`](#coreslot_maph) for the generation, and [`platform/file_watch.h`](#platformfile_watchh) for the noticing.

---

## `assets/library.h`

One registry per kind of asset, already wired up, plus the one call that hot-reloads all of them.

| | |
|---|---|
| `Library::images` · `textures` · `shaders` · `fonts` · `sounds` | `Registry<Image>`, `Registry<gfx::Texture2D>`, `Registry<gfx::Shader>`, `Registry<render2d::Font>`, `Registry<audio::Sound>` |
| `Library::texture_options` | `TextureOptions` — filters, wraps, swizzle, mipmaps, and how many channels to decode to. Read **at load time** |
| `Library::set_audio_device(device)` | Gives the sound registry its loader and its retire function. `nullptr` clears both |
| `Library::reload_changed()` | Polls every watched file across all five. Returns how many were rebuilt |
| `Library::set_poll_interval(seconds)` | |
| `Library::clear()` | Retires and frees everything, sounds first |
| `texture_format_for(channels)` | The GPU format for a channel count, or nothing. 1 → `R8`, 2 → `RG8`, 4 → `RGBA8`; **3 has none** |

```cpp
d1::assets::Library assets;
assets.set_audio_device(&device);               // before loading sounds

auto sheet = assets.textures.load("textures/tiles.png");
auto flat  = assets.shaders.load("shaders/flat");   // the stem: .vert and .frag

assets.reload_changed();                        // once a frame
if (const d1::gfx::Texture2D* t = assets.textures.get(sheet)) t->bind(0);
```

**A shader's key is the stem.** `load("shaders/flat")` reads `flat.vert` and `flat.frag` and watches both, so saving either one rebuilds the program.

**Sounds have no loader until `set_audio_device()` has been called**, on purpose. A missing loader is one log line; a sound swapped under a playing voice is a read of freed memory on the audio thread.

**Four channels load as `RGBA8`, not `SRGB8A8`.** `SRGB8A8` converts to linear when a shader reads it and nothing in this engine converts back on the way out — no shader does the encode and nothing calls `glEnable(GL_FRAMEBUFFER_SRGB)` — so it would make every midtone too dark. The format is there for the linear pipeline a 3D renderer will want.

**A key may be relative or absolute.** A relative one is joined to the asset root; an absolute one replaces it, which is how `19_assets` watches files in the system temp directory.

Per-asset texture settings are not a table here: set `texture_options`, load, set it back — or hand the registry your own loader with `set_loader()`, which is three lines and can do anything.

---

# world

The entity layer: what exists in a game, and what each of those things is made of. Depends on `core/` and `math/` only — no rendering, no platform, so all of it tests with no window.

## `ui/layout.h`

Where things go. Rectangles, a row/column model with padding and spacing, anchoring to the edges of a screen, and the rule for which widget the focus moves to. No renderer, no window, no input device — all of it is arithmetic over rectangles.

| | |
|---|---|
| `struct Rect` | `min` `max` · `width()` `height()` `size()` `centre()` `empty()` `contains(point)` |
| `rect_from_size(at, size)` · `intersect(a, b)` · `inset(r, amount)` | A negative inset shrinks, which is what padding is |
| `enum class Axis` | `Column` `Row` |
| `enum class Align` | `Inherit` `Start` `Centre` `End` `Stretch` |
| `enum class Anchor` | The nine: `TopLeft` … `BottomRight` |
| `struct Extent` | One number: `> 0` pixels, `= 0` content, `< 0` share the leftover by weight |
| `fit_content` · `pixels(n)` · `grow(weight = 1)` | The three, named |
| `struct Item` | `content` `along` `across` `cross` |
| `struct LayoutParams` | `axis` `padding` `spacing` `cross` |
| `item_along(item, axis)` · `item_across(item, axis)` | |
| `fit_size(params, items)` | How big a container must be to hold them — "size a panel to its contents" |
| `layout_items(bounds, params, items, out)` | One rectangle per item. Writes no more than `out` has room for |
| `anchor_rect(screen, size, anchor, margin)` | |
| `enum class Nav` | `Left` `Right` `Up` `Down` |
| `navigate(rects, from, dir)` | Geometric focus movement; -1 when there is nothing that way |
| `navigate_linear(count, from, step)` | The Tab order. **Wraps**, so it can never run out |

### Directions alone are not enough

Moving the focus by geometry **strands widgets in 1.1% of scattered layouts**, leaving up to two of them unreachable by any sequence of presses — measured over 4,000 random fields before a line of this was written. On the shapes a menu actually has it is perfect: a column of buttons and a grid of buttons were fully reachable in 500 of 500 trials each.

So the two are not alternatives. **Directions are the convenience; `navigate_linear` is the guarantee** — it wraps, it cannot run out, and it reached every widget in 2,000 of 2,000 trials. A UI with only arrow keys is a UI with unreachable buttons in it, and that is a fact about geometry rather than about this implementation.

`navigate()` scores a candidate by how far along the direction it is plus **double** how far off the line it sits, so a widget directly below beats one that is nearer but off to the side — which is what makes a column walk down rather than wander.

### Layout, and the two claims that are not one claim

Placing *n* items is `padding`, then each item's length, with `spacing` between neighbours: checked against an independent sum over 89,713 placements, agreeing to 1.2e-4.

**A container too small overflows rather than squashing.** When the fixed items already need more room than there is, there is no leftover to share. Asserting that alongside "the growers take exactly the rest" is what made the first version of the proof fail against correct code — they are different claims and only the second one needs a leftover to exist. Overflowing is the better failure: a squashed button looks like a design choice, an overflowing one obviously does not.

**An explicit size across the axis beats the container's alignment.** `Stretch` is what a container does to items with no opinion, not an override of the ones that have one — without that rule a button in a row is as tall as the row.

**`Align::Inherit` is separate from `Align::Stretch`** because one name meaning two things is a name that will be read wrong. An item says `Inherit` to decline having an opinion; a container says `Stretch` to fill. They were the same value until a test asked for a stretched item inside a start-aligned container and got a start-aligned one.

### Anchoring, and half-open rectangles

An anchored panel keeps its distance from **its own** corner at any window size — 1.2e-4 px of drift across 50,000 random resizes. A panel larger than the screen keeps its size and hangs off the edges rather than being shrunk, because squashing it would hide the one thing its author needs to know.

Rectangles are **half-open**: a point on the min edge is inside, one on the max edge is not. That is what stops two touching widgets both claiming the same pixel, checked over every point of a 100x50 pair — and it also leaves no gap between them.

## `ui/theme.h`

Every colour and measurement the UI draws with, in one struct of public fields.

| | |
|---|---|
| `struct Theme` — colours | `dim` `panel` `panel_border` · `control` `control_hover` `control_active` `control_disabled` · `accent` `accent_hover` `accent_active` · `text` `text_dim` `text_on_accent` · `track` · `focus_ring` |
| — measurements | `corner_radius` `panel_radius` `border` `padding` `spacing` `control_height` `slider_track` `slider_knob` `toggle_width` |
| — text | `text_size` `title_size` `text_pad` |
| — focus | `focus_ring_width` `focus_ring_gap` |
| — feel | `hover_fade` `press_fade` `hover_curve` |
| `dark_theme()` · `light_theme()` | |

```cpp
d1::ui::Theme theme = d1::ui::dark_theme();
theme.accent         = { 0.90f, 0.30f, 0.50f, 1.0f };   // your game's colour
theme.corner_radius  = 14.0f;                            // rounder
theme.control_height = 44.0f;                            // chunkier
ui.set_theme(theme);
```

**Restyling the whole interface is a handful of assignments**, because no widget carries its own numbers — they all read these. `examples/17_ui` ships four looks, and three of them are between three and seven lines away from the first. A theme is plain data, so it can also be built in a tool, stored in a save file, or tweened between.

**What it cannot restyle** is hand-drawn art: an ornate carved frame needs a nine-slice texture, which is not here yet and which will arrive as more fields on this same struct rather than as a second system.

**A widget can still override the theme for one call** — the styles in `ui/context.h` take a colour whose alpha of zero means "use the theme". The theme is the default, not a law.

**The focus ring is drawn outside the control**, never inset, so it cannot cover the thing it is pointing at.

## `ui/context.h`

The interface a **player** sees: panels, buttons, toggles, sliders, labels, bars and images, drawn with `ShapeRenderer`, `Text` and `SpriteBatch`.

**This is not Dear ImGui and may never become it.** ImGui is developer tooling; anything a player sees is ours. See [the ImGui line](README.md#the-imgui-line).

| | |
|---|---|
| `using Id` · `hash_id(seed, text)` · `no_id` | What tells one widget from another between frames |
| `enum class Window` | `Base` `Popup` `Tooltip` — a whole layer is drawn before the next one starts |
| `struct PanelStyle` | `anchor` `margin` `size` `title` `dim_behind` `window` `background` |
| `struct WidgetStyle` | `colour` `text_colour` `size` `enabled` `text_align` |
| `struct LabelStyle` | `colour` `size` `align` `dim` |
| `Context::create(shapes, batch, atlas, font)` | Borrows them; a game already has them |
| `theme()` · `set_theme(theme)` | |
| `begin(input, screen, dt)` · `end()` · `flush(vp, w, h)` | |
| `begin_panel(style)` · `end_panel()` | |
| `begin_row(spacing)` · `end_row()` · `begin_column(spacing)` · `end_column()` | Spacing below zero means the theme's |
| `label(text, style)` · `title(text)` | |
| `button(text, style)` | True on the frame it is released with the pointer still on it |
| `toggle(text, value, style)` · `slider(text, value, lo, hi, style)` | Write through a reference, and answer whether they changed it |
| `progress(fraction, text, style)` · `image(texture, size, uv)` | |
| `spacer(size)` · `separator()` | A spacer of zero grows, which is how a row is pushed apart |
| `push_id(salt)` · `pop_id()` | For widgets that share a label |
| `focused()` · `set_focus(id)` · `clear_focus()` | |
| `wants_mouse()` · `wants_keyboard()` | Same idea, and the same reason, as `DebugUI::wants_mouse()` |
| `widgets()` `tracked()` `last_shapes()` `last_glyphs()` | |
| `set_show_layout(bool)` | Draws every widget's rectangle over the top |

```cpp
ui.begin(input, { width, height }, dt);

ui.begin_panel({ .anchor = d1::ui::Anchor::Centre, .title = "Paused", .dim_behind = true });
    if (ui.button("Resume"))  paused = false;
    if (ui.button("Options")) screen = Screen::Options;
    ui.slider("Volume", volume, 0.0f, 1.0f);
    ui.toggle("Fullscreen", fullscreen);
ui.end_panel();

ui.end();
ui.flush(view_projection, width, height);
```

### Immediate mode, and the one thing that survives a frame

There are no widget objects: the UI is rebuilt from the game's own variables every frame, so it cannot disagree with them. It was chosen over a retained tree for a reason specific to this codebase — a retained UI is a tree of widgets with `virtual void draw()`, and [the style rule](README.md#code-style) bans inheritance hierarchies and RTTI, so writing one without virtuals means a tagged union and a switch, which the same rule excludes.

What it does need is a small store, keyed by id, for the few things that must outlive a frame: which widget the pointer is over, how far through its fade it is, and **where each widget was last frame**. Stale entries are pruned, so a list that changes every frame does not grow the store for ever.

### Layout is deferred, and it costs one honest thing

A widget call appends an item and returns its answer; only `end()` knows the whole tree, and that is when positions are worked out. That is what lets a panel be exactly as big as the five buttons inside it.

The cost: **a widget is hit-tested against where it was last frame.** For a menu that sits still this is invisible; for a layout that moves every frame it can mis-click, and the fix is to give that widget a fixed size, which removes the lag. The rectangle comes from the same store as the hover fades, so it costs no extra memory.

### Drawing: shapes, then text, once per window layer

Shapes and text go to two renderers with two flushes, so text always lands on top of shapes — right for ordinary widgets, wrong for anything that floats, since a popup's background would be drawn under the panel label beneath it. So items carry a window layer and `flush()` walks the layers in order. A flush was measured at **4.3 µs** in step 13, so three layers is about 26 µs.

### A button waits for the release

True on the frame the pointer is released *with the cursor still on the widget*, which is what lets a player press, change their mind, and slide off. The press is cleared at the **end** of the frame rather than the beginning: clearing it first means no widget ever sees the release that ends its own press, so nothing that waits for a release fires at all.

### Keyboard and gamepad are not an afterthought

Tab and Shift-Tab walk the linear order, the arrows and the d-pad move by geometry, and Enter, Space or the pad's A button activate the focused widget — consumed, so one press cannot activate two. A direction with nothing that way falls back to the linear order. The focus is dropped when the widget holding it stops being drawn, or Tab would do nothing for ever after a screen change.

### Text is copied into a per-frame arena

A `string_view` into the caller's argument dangles the moment a label is built with `std::format`, and a `std::string` per widget is an allocation per widget per frame. One arena, cleared each frame, keeps its capacity.

## `world/entity.h`

Two integers that name a thing, and stay honest after it dies.

| | |
|---|---|
| `struct EntityId` | `index` + `generation`. **A default one is invalid**, and means "nobody" |
| `EntityId::valid()` | False for a default-constructed id |
| `next_generation(current)` | The next generation for a reused slot, skipping 0 |

```cpp
EntityId goblin = scene.spawn();
scene.destroy(goblin);

scene.alive(goblin);            // false, now and forever
scene.get<Health>(goblin);      // nullptr, even once the slot is reused
```

**Why not a pointer.** A game deletes things while other things still refer to them — the enemy that died while a missile was chasing it, the item picked up while its tooltip was open. A pointer to a deleted object is a crash, or worse, a valid-looking pointer to whatever was allocated in its place. An `EntityId` cannot do that: the generation makes a stale one *detectable*, so asking gets you a "no" instead of somebody else's data.

Same trick as [`core/SlotMap`](#coreslot_maph) and deliberately a **separate type**, so the compiler stops an asset handle being passed where an entity belongs.

**Generation 0 is never issued**, which is what makes `EntityId{}` a safe "nobody". `next_generation()` exists as its own function for one reason: wrapping a 32-bit counter takes about four billion destroys of one slot, so no realistic fuzz run reaches it — proven, not assumed, when deleting the skip left a 200,000-operation random test completely green. Pulled out like this, the case that matters is a one-line test.

## `world/component_store.h`

Every component of one type, in one packed array, with the entity each belongs to.

| | |
|---|---|
| `using ComponentTypeId` · `component_type_id<T>()` | Identity for a type without RTTI |
| `ComponentStore<T>::add(entity, value)` | **Overwrites** if one is already there |
| `ComponentStore<T>::remove(entity)` | `bool`. Swaps the last element into the gap |
| `ComponentStore<T>::get(entity)` | `T*`, or **nullptr for a stale entity** |
| `ComponentStore<T>::contains(entity)` | |
| `ComponentStore<T>::size()` · `empty()` · `clear()` | |
| `ComponentStore<T>::for_each(fn)` | `fn(EntityId, T&)`, **backwards** — see below |
| `ComponentStore<T>::entities()` · `values()` | The packed arrays. Position `i` matches position `i` |

**It is a sparse set**, which is how one structure is good at both things a game needs. Three arrays: the components packed with no gaps, which entity owns each one in the same order, and a lookup from entity index into those. Walking them all is a straight line through memory; looking one up is two array reads. An array-per-entity is good at the first and hopeless at the second, and a map is the reverse.

**`for_each` walks backwards, on purpose.** `remove()` fills the gap by moving the last element into it, so a forwards walk that removed the current element would skip whatever got swapped in. Backwards, the swapped-in element always lands at a position already visited — which makes "destroy the thing I am looking at" safe, and that is the commonest thing a system does. **Adding during a walk is still not safe**; queue those and add them afterwards.

**The store refuses a stale entity on its own**, without asking anything else whether that entity still lives: the dense array stores the whole `EntityId`, generation included, so `get()` compares and says no. `Scene::get` checks `alive()` before it ever reaches the store, so this matters for code holding a `ComponentStore&` directly.

`component_type_id<T>()` is four lines and no machinery: a function template with a `static` local, whose *address* is unique per type and stable for the program's life. `typeid` would do the same with RTTI on; this costs nothing and works with it off.

## `world/scene.h`

The ECS. Spawn things, give them components, ask what they have, walk them.

| | |
|---|---|
| `Scene::spawn()` | Returns a live `EntityId` |
| `Scene::destroy(entity)` | `bool`. **Removes its components from every store** |
| `Scene::alive(entity)` | |
| `Scene::size()` · `empty()` · `clear()` | `size()` is live entities |
| `Scene::add<T>(entity, value)` | Overwrites an existing one. **Does nothing for a dead entity** |
| `Scene::get<T>(entity)` | `T*`, or nullptr if absent, dead **or stale** |
| `Scene::has<T>(entity)` · `remove<T>(entity)` · `count<T>()` | |
| `Scene::each<T>(fn)` | `fn(EntityId, T&)` over everything with a `T` |
| `Scene::store<T>()` | The `ComponentStore<T>` itself, created on first use |

```cpp
Scene scene;

EntityId crate = scene.spawn();
scene.add(crate, Transform{ .position = { 3, 0, 0 } });
scene.add(crate, Sprite{ .texture = wood });

// a system: walk one component type tightly, ask for the rest
scene.each<Velocity>([&](EntityId e, Velocity& v) {
    if (Transform* t = scene.get<Transform>(e)) t->position += v.value * dt;
});

scene.destroy(crate);          // every component goes with it
```

**A game object is not a class.** It is an id, plus whatever components happen to be attached to it. A crate is an id with a Transform and a Sprite; give the same id a Health and it can be damaged. Nothing was subclassed and nothing was rewritten, and the code that moves things does not know what else those things are. That is why there is no `GameObject` base class here to inherit from.

**Components are your types, not ours.** Any copyable struct works and the engine has never heard of it; the store for a type is created the first time it is used, so a game invents components without editing the engine.

**Two components at once is a walk plus a lookup**, as above — deliberately. A `view<Transform, Sprite>()` yielding both reads better and costs a variadic template, a custom iterator and ~150 lines nobody would want to read, which is what [the style rule](README.md#code-style) bans. The lookup is two array reads; if a profile ever objects, walk whichever store is smaller.

**Destroying the entity you are currently visiting is safe** — `each` inherits `for_each`'s backwards walk. Adding during a walk is not.

**`add` on a dead entity does nothing, quietly.** The alternatives are an assert that fires on the ordinary "it died this frame" case, or a return value nobody checks.

**Stores are found by a linear scan** over however many component types a scene uses. That is a handful in practice and a loop over a short vector beats a hash for those sizes; if a game ever has fifty, this is the line to revisit.

Type erasure is a `void*` plus the two functions that know what it really is — the same shape as [`Console`](#coreconsoleh)'s handlers, and for the same reason: a virtual base class would buy nothing here but a vtable and a rule about who may inherit from what.

## `world/hierarchy.h`

Attach one entity to another, so that moving the ship moves its turrets.

| | |
|---|---|
| `struct Parent` | `value` — who this entity hangs from. No `Parent` means a root |
| `struct LocalTransform` | `value` — a `Transform` relative to the parent. **The one a game writes** |
| `struct WorldTransform` | `matrix` — a `Mat4`, filled in by `update_hierarchy()`. Writing it by hand does nothing |
| `set_parent(scene, child, parent)` | **False on a dead entity or a cycle**, changing nothing |
| `clear_parent(scene, child)` · `parent_of(scene, entity)` | |
| `is_ancestor_of(scene, ancestor, entity)` | An entity counts as its own ancestor |
| `update_hierarchy(scene)` | Once a frame, after gameplay and before drawing |
| `destroy_tree(scene, root)` | Root and everything under it, now. Returns how many went |
| `world_position(scene, entity)` | The fourth column of the world matrix |
| `max_hierarchy_depth` | 256 — the walk gives up rather than spinning |

```cpp
EntityId ship   = scene.spawn();
EntityId turret = scene.spawn();
scene.add(ship,   LocalTransform{ { .position = { 0, 0, 0 } } });
scene.add(turret, LocalTransform{ { .position = { 0, 2, 1 } } });   // on the deck
set_parent(scene, turret, ship);

update_hierarchy(scene);          // once a frame, before drawing
world_position(scene, turret);    // where the turret actually is
```

**Parenting is components**, in the same `Scene` as everything else — so a game attaches them to whatever it likes, and [step 9's](#worldentityh) safety comes free: a destroyed parent is *detectable*, not a dangling pointer.

### Why `WorldTransform` is a `Mat4` and not a `Transform`

A `Transform` is position + quaternion + scale, and that triple **cannot express everything a parent can do to a child.** Rotating a non-uniformly scaled parent produces a *shear*, and no combination of position, rotation and scale is a shear, so composing two Transforms has to throw it away.

Measured before the code was written, 20,000 random pairs each:

| case | worst element error |
|---|---|
| uniform scale | 2.7e-05 (float noise) |
| **non-uniform parent, rotated child** | **2.7e+00** |
| non-uniform parent, unrotated child | 2.3e-05 (float noise) |

The middle row is not rounding, it is the wrong answer — a point on the child lands up to **1.98 metres** from where it belongs. The third row isolates the cause: non-uniform scale alone is harmless; it is rotation *under* non-uniform scale that shears. Matrices are closed under composition and a renderer wants one anyway, so storing a `Mat4` removes an error and a per-frame conversion together. The cost is 64 bytes instead of 40, and world rotation has to be decomposed rather than read off.

A test asserts both halves of this — that we match the matrix, and that the `Transform` route genuinely differs — so the design cannot quietly be "simplified" back.

### The rest of the rules

**It recomputes everything, every frame**, parents before children, each entity exactly once. There is no dirty flag to forget to set and no way to read a stale transform. The cost is a few matrix operations per entity per frame even for things that never move; if a profile ever objects, *that* is the moment to add dirty propagation.

**Order of creation does not matter.** The pass sorts parents before children itself, so a child created before its parent comes out right.

**Destroying a parent destroys its children.** `destroy_tree()` does it immediately. Plain `Scene::destroy()` knows nothing about parenting, so children survive that call — and the next `update_hierarchy()` collects them, however deep. Both routes end in the same place; only the timing differs. Detach a child first if it should outlive its parent.

**Detaching keeps the local transform**, so a child snaps to wherever that puts it relative to the world rather than staying put on screen.

**Cycles cannot be created**: `set_parent()` refuses to make an entity its own ancestor. `update_hierarchy()` detects one anyway and treats the node as a root — a backstop worth having, because a hung frame is far worse than a wrong transform and much harder to diagnose. Removing it makes the test suite **hang** rather than fail, which is how it was confirmed to matter.

**Children are found by scanning the `Parent` store** when `destroy_tree()` needs them, rather than by keeping child lists up to date all the time. Destroying is rare; reparenting is not.

## `world/spatial.h`

Answers "what is near here" and "what can the camera see" without looking at everything.

| | |
|---|---|
| `SpatialGrid(cell_size = 16)` | **The cell size is the only decision here** — see below |
| `SpatialGrid::insert(entity, bounds)` · `insert(entity, position)` | Inserting again **moves** it rather than duplicating |
| `SpatialGrid::remove(entity)` · `contains(entity)` · `clear()` | |
| `SpatialGrid::query(AABB, out)` · `query(Sphere, out)` | Clears `out`, then appends. Each entity **once** |
| `SpatialGrid::query(Frustum, world_bounds, out)` | Cells are tested against the frustum before their contents |
| `SpatialGrid::bounds_of(entity)` | What it was filed with, or nullptr |
| `SpatialGrid::size()` · `empty()` · `occupied_cells()` | |
| `SpatialGrid::cells_spanned(box)` | How many cells a query would visit — ask before a big one |
| `SpatialGrid::cell_size()` · `set_cell_size(n)` | Changing it refiles everything |
| `SpatialGrid::cell_of(position)` · `bounds_of_cell(coord)` | |
| `struct CellCoord` · `CellCoordHash` | Integer cube coordinates; negative is normal |

```cpp
SpatialGrid grid(25.0f);
grid.insert(rock, rock_bounds);

std::vector<EntityId> found;
grid.query(Sphere{ here, 10.0f }, found);        // what is within 10 metres
grid.query(camera.frustum(), world_box, found);  // what the camera might see
```

**Cells live in a hash, not an array**, so only cubes that contain something exist. The world needs no declared size and no declared origin: a 100 km world costs the same as a 100 m one, negative coordinates are ordinary, and empty space costs nothing. The dense-array version was measured first and took **1564 ms** to build a case the hash builds in **10 ms**, because it allocated a cell for every gap in a world that was almost entirely gap.

### Choosing the cell size

A query visits every cell it overlaps, whether or not anything is in it — so cost follows how the cell compares to the **query**, not to the world or the objects. Measured, 200k entities in a 100 km world, 500-unit queries throughout:

| cell | query spans | vs. checking everything |
|---|---|---|
| 1000 | 1 cell | **828x faster** |
| 500 | 2 | 323x |
| 250 | 4 | 80x |
| 125 | 8 | 16x |
| 60 | 17 | 2x |
| 10 | 100 | **85x slower** |

Each halving of the cell multiplies cells-per-query by eight. **Pick a cell about the size of a typical query.** Much smaller and the structure eventually costs more than not having it — the last row visits a million cells to find a handful of entities. `cells_spanned()` is there to check a suspicious query. If a game needs queries of wildly different sizes, two grids beat one compromise.

### Why there is no octree yet

It was planned, and the numbers are why it was not written. A hash grid with a sensible cell already beats brute force by two to three orders of magnitude on every distribution tried — including the clustered, mostly-empty world an octree is supposed to be for, which still came out **877x** faster. A tree earns its place when one set of objects must serve queries of very different sizes at once; nothing in the engine does that yet. It gets written when a profile asks, not before.

**Queries return a set, not a bag.** An entity spanning several cells would otherwise come back once per shared cell, and a caller counting hits or applying damage would do it several times. De-duplication is a stamp per entity slot against a per-query counter, so nothing is allocated or cleared between queries.

**Removing drops cells that become empty**, or a world that has been walked through once keeps the cost of everywhere it has ever been.

## `world/floating_origin.h`

Lets a game be far bigger than a float can describe.

| | |
|---|---|
| `struct WorldPosition` | `value` — a `DVec3`, the true position in metres |
| `FloatingOrigin(rebase_distance = 2000)` | Metres the camera may stray before the origin follows |
| `FloatingOrigin::follow(position)` | **True on the frames it actually moved** |
| `FloatingOrigin::origin()` · `set_origin(p)` · `rebase_count()` | |
| `FloatingOrigin::rebase_distance()` · `set_rebase_distance(m)` | |
| `FloatingOrigin::to_local(world)` → `Vec3` | **Subtracts in double, then narrows.** The whole point |
| `FloatingOrigin::to_world(local)` → `DVec3` | |
| `FloatingOrigin::distance_from_origin(world)` | |
| `apply_floating_origin(scene, space)` | Fills each `LocalTransform` from its `WorldPosition` |

```cpp
FloatingOrigin space;                                  // rebases every 2 km
scene.add(ship, WorldPosition{ { 6.4e6, 0.0, 0.0 } }); // 6400 km out
scene.add(ship, LocalTransform{});

space.follow(camera_world_position);   // once a frame
apply_floating_origin(scene, space);   // then update_hierarchy()
```

### Why it is needed, in numbers

A float has 24 bits of mantissa, so its smallest step at distance *d* is about *d* / 8,000,000:

| distance from origin | smallest float step | a 1 cm move? |
|---|---|---|
| 100 m | 0.000008 m | fine |
| 10,000 m | 0.000977 m | fine |
| **1,000,000 m** | **0.0625 m** | **lost** |
| 10,000,000 m | 1.0 m | lost |
| 1,000,000,000 m | 64.0 m | lost |

At a thousand kilometres out a float cannot tell a thing from the same thing a centimetre to the left. Everything shudders, and no care in the renderer fixes it — the information is gone before the renderer sees it.

### What rebasing buys, and why the default is 2 km

With the origin near the camera the numbers reaching a float are small again, and the error depends on how far the origin has drifted, **not** on how far the world extends:

| origin drift | worst position error |
|---|---|
| 100 m | 0.00000026 m |
| 1,000 m | 0.000023 m |
| 5,000 m | 0.000099 m |
| 100,000 m | 0.0033 m |

Two kilometres holds the error near 20 micrometres — four orders of magnitude below anything visible. Rebasing costs one subtraction per object, so a tighter threshold is not expensive, only more frequent.

**`to_local` subtracts in double and narrows afterwards.** Narrowing first and subtracting in float is the mistake this file exists to prevent, and it is the one everybody makes by accident. A mutation that swapped the order is caught by the tests.

**The threshold is a distance, not a box.** Checking each axis separately would let the camera get 1.7x further away than intended before rebasing.

**A 2D platformer never touches any of this.** It is opt-in: a game that adds no `WorldPosition` pays nothing, and `Vec3` stays the type the rest of the engine speaks. Only entities with **both** `WorldPosition` and `LocalTransform` are touched, so astronomically-placed objects and ordinary parented ones mix in one scene — a cockpit instrument stays a float-space child of the ship while the ship itself is placed by this.

**Beware round numbers when testing precision.** 1000.0 and 2000.0 are exactly representable in a float, so measuring with them reports zero error and proves nothing. The first version of the proof did exactly that. Every figure above was measured with awkward fractional offsets.

---

# game

The glue every program built on this engine would otherwise write out by hand: the window, the frame, and the screens a game is made of. The top of the dependency chain — it may include anything, and nothing includes it.

## `game/scene_stack.h`

The screens a game is made of — a menu, the game, a pause overlay — in a stack, with the rule for which ones run and which ones draw.

| | |
|---|---|
| `struct Scene` | `name`, and the optional callbacks `on_enter` · `on_exit` · `on_pause` · `on_resume` · `update(dt)` · `fixed_update(dt)` · `draw(alpha)` |
| `Scene::draw_below` · `update_below` | What the scene **underneath** this one still gets. Both default to false |
| `SceneStack::push(scene)` · `pop()` · `replace(scene)` · `clear()` | Asked for now, carried out at the next frame boundary |
| `SceneStack::has_pending()` · `apply_pending()` | Whether a change is waiting, and carrying it out early |
| `SceneStack::update(dt)` · `fixed_update(dt)` · `draw(alpha)` | Applies anything pending, then visits the scenes the flags reach |
| `SceneStack::top()` · `at(i)` · `size()` · `empty()` | `at(0)` is the bottom. Both return `nullptr` out of range |
| `SceneStack::updating_count()` · `drawing_count()` | How many scenes from the top get each this frame |

```cpp
d1::game::SceneStack scenes;
scenes.push({ .name   = "game",
              .update = [&](float dt) { world.step(dt); },
              .draw   = [&](float)    { world.draw(); } });

// ...and from inside that update, when Escape is pressed:
scenes.push({ .name       = "pause",
              .draw       = [&](float) { menu.draw(); },
              .draw_below = true });          // the world stays visible
```

**A stack rather than a current-screen pointer, because of the pause menu.** Pausing does not replace the game, it covers it: the world stops and is still drawn behind. One pointer cannot express that without the menu knowing how to draw what is underneath it. `draw_below` and `update_below` do, and that pair of words *is* what "paused" means.

**Each scene's flag admits the one below it.** The top scene always runs and always draws; from there the walk reads the flag on the scene above and stops at the first one that does not set it. Reading it off the wrong scene is the difference between a menu that shows the world and one that hides it.

**Drawing is bottom-up**, so the top scene draws last and therefore on top. A pause menu drawn before the world it covers is invisible, which looks like a menu that never opened.

**Every change is deferred to a frame boundary.** A scene calling `pop()` from inside its own `update()` would otherwise be destroyed mid-call — the stack would erase the `std::function` that is running and the capture it is reading goes with it. So changes are recorded and applied between frames, several in one frame are applied in the order asked for, and a scene may safely pop itself on the frame it decides to.

**`apply_pending()` does nothing while a scene callback is running**, for the same reason: applying a change there would erase entries from the vector `update()` or `draw()` is walking.

**A scene is a struct of callbacks, not a base class.** `virtual void update()` is an inheritance hierarchy, which the style rule bans; [`ui/context.h`](#uicontexth) met the same wall at step 17 and recorded that a tagged union and a switch are excluded too. `std::function` members are the third option, the way [`anim/Timeline`](#animtimelineh) and [`assets/Registry`](#assetsregistryh) already hold a callback carrying state.

**The stack does not own your scenes** — it holds the callbacks, and whatever those capture must outlive it. Same arrangement as `TextureAtlas` holding a `const Texture2D*`; `assets::Registry` is the deliberate exception, because owning is its job.

No engine header is included by this file, so all of it tests with no window.

---

## `game/app.h`

The window, the GL context, the frame clock, input, the console and the developer UI, in one object — and the loop around them.

| | |
|---|---|
| `AppDesc` | `window`, `fixed_dt`, `clear_colour`, `clear_each_frame`, `reversed_z`, `debug_ui`, `console`, `terminal`, `print_gl_info`, `debug_ui_key`, `quit_when_empty` |
| `App(desc)` · `ok()` | Construct-and-check, like `Window` and `AudioDevice` |
| `App::begin_frame()` | Polls input and events, advances the clock, drains terminal commands, opens the developer UI's frame, sets the viewport and clears. **False when it is time to stop**, so it reads as a `while` condition |
| `App::end_frame()` | Closes the developer UI's frame and presents |
| `App::run(scenes)` | The whole loop around a `SceneStack`. Returns 0, so `return app.run(scenes);` is a complete `main()` |
| `App::dt()` · `fixed_dt()` · `alpha()` · `step_fixed()` | The frame's numbers, from `core/clock.h`'s `FrameTimer` |
| `App::request_quit()` · `quitting()` | |
| `App::window()` · `input()` · `actions()` · `console()` · `debug_ui()` · `timer()` | The pieces it owns |
| `App::aspect()` · `frame_times()` · `frame_count()` | |

```cpp
int main() {
    d1::game::App app({ .window = { .title = "my game" } });
    if (!app.ok()) return 1;

    d1::game::SceneStack scenes;
    scenes.push(/* ... */);
    return app.run(scenes);
}
```

Or keep your own loop, which is what every example before step 20 does:

```cpp
while (app.begin_frame()) {
    while (app.step_fixed()) physics.step(app.fixed_dt());
    draw(app.alpha());
    app.end_frame();
}
```

**The measurement this exists for: the twenty-three examples in this repository open with a median of 85 lines before their first frame**, and the same ones keep appearing — a window and its `ok()` check in 21 of them, `enable_debug_output()` in 21, `print_gl_info()` in 20, a `FrameTimer` in 19, an `ActionMap` in 17, a `Console` and a `TerminalInput` in 14, a `DebugUI` in 11, the same 180-frame timing ring in 12. `20_game`'s `main()` is five lines.

**It does not take the loop away.** `run()` is written in terms of `begin_frame()` and `end_frame()` and is about fifteen lines; a game that outgrows it writes the loop out and loses nothing.

**What it deliberately does not own:** a renderer, an asset library, or anything that decides how a game looks. A `SpriteBatch` appears in 9 of 23 examples and a `Font` in 8 — real, but not universal, and a 3D game wants neither.

**One key lives here**, `AppDesc::debug_ui_key`, defaulting to F1 because 13 of 23 examples bound F1 by hand. That is not a softening of step 8d's "the engine owns the switch, the game owns the key": `platform::DebugUI` still has no opinion, and `game/` is the layer whose job is to have the opinions the layers below refuse to have. Set it to `Key::Unknown` to turn it off.

**`run()` stops when the stack empties**, which is the way out of a program that is not a quit command. `quit_when_empty` turns that off for a game that starts with an empty stack while it loads.

## `game/save_file.h`

Named values in a text file — `key = value` lines under `[section]` headers. The format under both a save file and a config file.

| | |
|---|---|
| `KeyValue` | `key`, `value` — one line, as text |
| `Section::name()` · `has(key)` · `pairs()` | |
| `Section::get_bool/get_int/get_float/get_double/get_string/get_vec2/get_vec3(key, fallback)` | The fallback is used when the key is **missing** (silent) or **malformed** (logged) |
| `Section::add(key, value)` | |
| `SaveFile::from_text(text)` · `from_file(path)` | **Strict**: `std::optional`, empty when any line is unusable |
| `SaveFile::from_text_lenient(text)` | **Lenient**: skips unusable lines and counts them |
| `SaveFile::bad_lines()` | How many lines the lenient parse dropped; always 0 after a strict one |
| `SaveFile::sections()` · `section_count()` · `find(name)` · `count(name)` · `preamble()` · `add_section(name)` | Sections may repeat and are kept in file order |
| `SaveWriter::begin(section)` · `comment(text)` · `blank()` | |
| `SaveWriter::set(key, v)` | `bool`, `int`, `long long`, `float`, `double`, `string_view`, `const char*`, `Vec2`, `Vec3` |
| `SaveWriter::text()` · `write(path)` | `write()` is atomic — see `core/file.h` |
| `quote_value(v)` · `unquote_value(t)` | The escaping rule, exposed because it is what the round-trip test checks |
| `value_text(v)` | How this format spells one value. `SaveWriter` and `Config` both go through it |

```cpp
d1::game::SaveWriter w;
w.begin("player");
w.set("position", player.pos);
w.set("health", player.health);
for (const Enemy& e : enemies) {
    w.begin("enemy");                       // sections may repeat
    w.set("position", e.pos);
}
w.write(path);

std::optional<d1::game::SaveFile> save = d1::game::SaveFile::from_file(path);
if (!save) return;                          // no file, or not a save file
if (const d1::game::Section* p = save->find("player")) {
    player.pos    = p->get_vec2("position", {});
    player.health = p->get_float("health", 100.0f);
}
for (const d1::game::Section& s : save->sections())
    if (s.name() == "enemy") spawn(s.get_vec2("position", {}));
```

### Named, not positional — the decision the rest hangs off

The question a save format has to answer is not "text or binary", it is what happens when the game changes, because that is what development is. Measured at step 20b: a positional reader handed a file written before one field was added produced a **plausible** coordinate (`-34733.625`) and only then noticed it had run off the end — believable garbage, the worst failure available. A named format reads every old field exactly, lets the new one take its default, and does not care what order the fields were written in.

### Text, because binary's correctness argument turned out to be false

A float written with the shortest round-trip spelling and read back with `from_chars` was exact for **all 2,000,000 values tried** — random bit patterns and world coordinates alike, including `-0`, `inf`, `nan`, denormals and `FLT_MAX`. The spellings reached for first are the ones that lose: `{:.6g}` is wrong **96.7%** of the time and `{:.2f}` **55.9%**.

Text is also the most tolerant of a damaged file. Over 2,000 single-byte flips it read the wrong number of records **23** times, against **202** for positional binary and **485** for named binary — a flipped digit is a wrong number, while a flipped length byte desynchronises everything after it.

### What it costs

| Records | Bytes | Write | Read |
|---|---|---|---|
| 1,000 | 132 KB | 0.4 ms | 0.26 ms |
| 10,000 | 1.3 MB | 4 ms | 2.6 ms |
| 100,000 | 13.6 MB | 42 ms | 29 ms |

Text is 3.1x the bytes of positional binary. 100,000 records is a visible hitch and the point at which a save wants to not be on the frame thread.

**The writer uses `to_chars`, not `std::format`, and that is worth 3x** — 42.8 ms against 126.2 ms for 800,000 float fields of byte-identical output. A third spelling was measured and rejected: `std::format_to(back_inserter(s), ...)` is *slower* than building a temporary string, at 144.3 ms, which is the opposite of the usual advice.

### Two parsers, because a save and a config disagree about damage

`from_text` refuses the whole file at the first unusable line: half a loaded world is worse than a refused one, because the player is put back into a game missing whatever came after the damage with nothing saying so. `from_text_lenient` keeps every line that made sense — the config policy, and the subject of `config.h`.

### The escaping

A value is written **bare** whenever bare survives the round trip, because the file is meant to be read by a person. It is quoted only when it is empty, begins or ends with a space, contains a newline or carriage return, or starts with a quote. Inside quotes there are exactly four escapes — `\\`, `\n`, `\r`, `\"` — and an escape the format does not define **keeps both characters** rather than losing one. `#` starts a comment only at the beginning of a line, so a value may contain one unquoted.

### The rest of the rules

- A key written twice takes **the value furthest down**, which is what a person appending to a file expects. Every line is still kept, for a config writing itself back.
- Lines before the first `[section]` land in `preamble()`, so a file may open with a plain `version = 3`.
- A missing key is **silent** and a malformed one **logs**, because the first is the normal case a named format exists to serve and the second is a damaged file.
- `1.5x` is not `1.5`. A value must parse **whole**, or a typo in a hand-edited config silently becomes a number.

## `game/config.h`

The settings that survive a restart, in the `save_file.h` format with the opposite policy on damage.

| | |
|---|---|
| `Config::load(path)` | A missing file is a **first run**, not an error |
| `Config::from_text(text, path = {})` | |
| `Config::save()` · `save_as(path)` | Atomic; writes back keys it never asked about |
| `Config::get_bool/get_int/get_float/get_string/get_vec2(section, key, fallback)` | **Not const** — see below |
| `Config::set_bool/set_int/set_float/set_string/set_vec2(section, key, value)` | |
| `Config::has(section, key)` · `dirty()` · `bad_lines()` · `path()` · `document()` | |
| `Config::set_header(text)` | A `#` line at the top of the written file |

```cpp
d1::game::Config cfg = d1::game::Config::load(dir / "settings.cfg");

const int width = static_cast<int>(cfg.get_int("window", "width", 1280));
float     vol   = cfg.get_float("audio", "volume", 0.8f);

cfg.set_float("audio", "volume", 0.5f);
if (cfg.dirty()) cfg.save();
```

### Four rules, each of which could have gone the other way

- **A missing file is a first run.** Every game has one, and it must not log like a failure. A missing *save* is a real failure a game reacts to; a missing config is Tuesday.
- **One bad line loses that line, not the file.** A config is hand-edited, so it will be hand-broken, and throwing away every setting a player has over one typo is not defensible. This is `from_text_lenient`.
- **A key this build does not understand is kept and written back.** Two builds of a game share one file, and the older one must not delete the newer one's settings just by being run.
- **Reading a setting declares it.** `get_float("audio", "volume", 0.8f)` on a config that has never heard of it returns `0.8` *and records it*, so the file lists every setting the game actually has rather than only the ones somebody changed. After one run the file documents itself. This is why the getters are not `const`, and it is the one surprise in the class — `dirty()` is how you see it happen.

Those last two combine into something better than either: **a hand-broken config self-heals.** The damaged line is skipped on load, and the setting it held is re-declared at its default by the first read, so the next save has it back.

**`AppDesc` is filled in from a `Config` by the game, not by `app.h`.** A config has to be readable before the window it sizes exists, and an engine holding a list of known settings would be the engine deciding what a game has.

---

# tests

Not part of the `d1` library — nothing in the engine includes it. It is the other direction: test files include `tests/test.h` *and* the engine, and the runner finds them by itself.

## `tests/test.h`

Everything is a macro, and there are only three kinds: one to define a test, `CHECK_*` to assert and carry on, `REQUIRE_*` to assert and give up on that test.

| | |
|---|---|
| `D1_TEST(name)` | Defines and registers a test. `name` is an identifier, and it is what the runner prints and filters on |
| `CHECK(cond)` | Records a failure and **keeps going**, so one run reports everything that is broken |
| `CHECK_EQ(a, b)` · `CHECK_NE` | Prints both values on failure |
| `CHECK_LT` · `CHECK_LE` · `CHECK_GT` · `CHECK_GE` | Same, for ordering |
| `CHECK_NEAR(a, b, tol)` | Floats. Fails if they differ by more than `tol`, and fails on NaN |
| `CHECK_NEARLY_EQ(a, b, tol)` | Vectors, quaternions, matrices, transforms — anything with a `nearly_equal` |
| `REQUIRE(cond)` · `REQUIRE_EQ(a, b)` · `REQUIRE_NEAR(a, b, tol)` · `REQUIRE_NEARLY_EQ(a, b, tol)` | Record the failure, then **return from the test**. For when carrying on would crash |
| `d1::test::eps` | `1e-5`. The conventional tolerance for float maths |
| `d1::test::run_all(argc, argv)` | What `main` calls. Returns the number of failed tests |

```cpp
#include "d1/core/slot_map.h"
#include "tests/test.h"

D1_TEST(removed_handle_goes_stale) {
    d1::SlotMap<int> map;
    const d1::Handle h = map.insert(7);
    map.remove(h);

    CHECK(map.get(h) == nullptr);
    CHECK_EQ(map.size(), 0u);
}
```

Add a `.cpp` file anywhere under `tests/` and it is picked up on the next build — no list to update, no header to write, no registration to remember. A global object's constructor does the registering before `main` runs.

```bash
./build/debug/tests/d1_tests              # everything
./build/debug/tests/d1_tests slot_map     # only tests whose name contains "slot_map"
./build/debug/tests/d1_tests --no-colour  # plain output, for piping to a file
```

The exit status is the number of failed tests, so `&&` works in a shell. A run that matches nothing exits 1 rather than pretending to succeed.

**Two things to know when writing tests.** `CHECK_EQ` and friends print both values, so both sides must be formattable by `std::format` and copyable — numbers, `bool`, strings and every `math/` type already are, and for anything else (a pointer against `nullptr`) use plain `CHECK(a == b)`. Copyable rather than by-reference is deliberate: `CHECK_EQ(make_matrix()[0], x)` returns a reference *into* a temporary, and holding that by reference would read freed memory. And a test that trips `D1_ASSERT` takes the whole run down with it, because `D1_ASSERT` calls `abort()` — that gap is [known and accepted](README.md#testing), not solved.
