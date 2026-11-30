// examples/19_assets/main.cpp
//
// Step 19 - the first example whose subject is not something you can point at
// on screen. An asset registry does its work by *not* doing work: it decodes a
// file once, hands out a handle, and quietly rebuilds the thing when the file
// changes. So this example is built to make all three of those visible.
//
// **Everything on screen is loaded through one d1::assets::Library.** The
// tiles, the background shader, the text you are reading and the beep are five
// registries, and the panel on the right is the registry's own bookkeeping -
// what each asset is keyed by, how many holders it has, how many times it has
// been rebuilt, and how many files a change would be noticed on.
//
// **The files it watches live in the system temp directory, not in the
// repository.** They are copies, made at startup, which is what lets this
// example rewrite them while it runs without leaving a mess in `assets/`. It
// also exercises the case where a key is an absolute path rather than a name
// under the asset root - both work, and the panel shows which is which.
//
// The four things worth doing, in order:
//
//   R  swaps the tile sheet for a different palette, by copying the other PNG
//      over the file being watched. That is exactly what an artist saving a
//      new version looks like to a file watcher, and the whole screen changes
//      within a quarter of a second with nothing being told to.
//
//   B  writes nonsense into that same file. The reload *fails*, a warning is
//      logged, and **the picture does not change** - the last thing that
//      loaded stays. That is the rule that stops a half-written file blanking
//      the screen every time an editor saves, and it is easier to believe once
//      you have watched it not happen.
//
//   S  rewrites the background's fragment shader. A shader is the one asset
//      that is two files behind one name, and the panel's `files` column says
//      2 for it and 1 for everything else.
//
//   U  releases one hold on the tile sheet. At zero holders the asset is freed,
//      every handle to it goes stale, and the tiles vanish - which is the other
//      half of what a handle is for. L takes a hold again and reloads it.
//
// The beep is the subtle one. It plays on a loop, and M rewrites its WAV at a
// different pitch while it is playing. A sound's samples are read by the audio
// thread through a plain pointer, so replacing them under a playing voice is a
// read of freed memory - which is why the sound registry is given the audio
// device and stops the sound before it swaps. Under the debug preset's Address
// Sanitizer, getting that wrong is an immediate abort rather than a rare click.
//
// Controls:
//   R  swap the tile sheet       B  corrupt it     F  repair it
//   S  rewrite the shader        M  re-pitch the beep
//   L  take a hold               U  release one    F5  reload everything
//   F1 developer panel           Q  quit
//
// The console works here and in the terminal you launched from, so this can be
// checked without watching it:
//
//     printf 'stats\nswap\nstats\nbreak\nstats\nquit\n' | ./19_assets
//
// ...but feed those about a second apart. Every line typed at once lands in
// the same frame, and `stats` would then report the frame before the command
// above it - and a reload takes a poll of the file's timestamp to be noticed.

#include "d1/assets/library.h"
#include "d1/assets/registry.h"
#include "d1/audio/sound.h"
#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/mesh.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "d1/math/vec.h"
#include "d1/platform/action_map.h"
#include "d1/platform/audio_device.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"
#include "d1/render2d/texture_atlas.h"

#include <imgui.h>

#include <glad/gl.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// --------------------------------------------------------------- the copies
//
// Everything this example is allowed to overwrite lives here. The repository's
// own assets are only ever read.

fs::path live_dir() {
    const fs::path dir = fs::temp_directory_path() / "d1_19_assets";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

bool copy_over(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) d1::log_error("could not copy {} -> {}: {}", from.string(), to.string(), ec.message());
    return !ec;
}

// ------------------------------------------------------------ a WAV by hand
//
// Forty-four bytes of header and then the samples. The engine has a WAV
// *reader* and no writer, and this is a game-side file rather than an engine
// one, so it is written here - which is also what makes the beep's pitch
// something this example can change while it is running.

void write_beep(const fs::path& path, float hz, float seconds, int rate = 48000) {
    const int frames = static_cast<int>(seconds * static_cast<float>(rate));

    std::vector<std::int16_t> samples(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rate);
        // A short envelope at each end, so a looping beep does not click.
        const float edge     = 0.01f;
        const float attack   = t < edge ? t / edge : 1.0f;
        const float release  = (seconds - t) < edge ? (seconds - t) / edge : 1.0f;
        const float envelope = attack * release;
        const float value    = std::sin(6.2831853f * hz * t) * 0.35f * envelope;
        samples[static_cast<size_t>(i)] = static_cast<std::int16_t>(value * 32767.0f);
    }

    const std::uint32_t data_bytes = static_cast<std::uint32_t>(samples.size() * 2);
    const std::uint32_t byte_rate  = static_cast<std::uint32_t>(rate) * 2;

    std::ofstream out(path, std::ios::binary);
    auto put32 = [&out](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    auto put16 = [&out](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };

    out.write("RIFF", 4);
    put32(36 + data_bytes);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    put32(16);
    put16(1);                                        // PCM
    put16(1);                                        // one channel
    put32(static_cast<std::uint32_t>(rate));
    put32(byte_rate);
    put16(2);                                        // bytes per frame
    put16(16);                                       // bits per sample
    out.write("data", 4);
    put32(data_bytes);
    out.write(reinterpret_cast<const char*>(samples.data()), static_cast<long>(data_bytes));
}

// ------------------------------------------------------------- the shaders
//
// Written out rather than shipped, for the same reason as the WAV: so that S
// can rewrite one of them. The vertex half never changes, which is the point -
// a shader is two files, and saving either one rebuilds the program.

constexpr const char* background_vert = R"(#version 460 core
layout(location = 0) in vec2 a_position;
out vec2 v_uv;
void main() {
    v_uv        = a_position * 0.5 + 0.5;
    gl_Position = vec4(a_position, 0.0, 1.0);
}
)";

constexpr const char* background_frag_a = R"(#version 460 core
in  vec2 v_uv;
out vec4 frag_colour;
uniform float u_time;
void main() {
    // A slow diagonal drift. Save this file and it changes within a quarter
    // of a second, without the program restarting or the tiles reloading.
    float band = sin((v_uv.x + v_uv.y) * 6.0 - u_time * 0.6) * 0.5 + 0.5;
    vec3  low  = vec3(0.05, 0.06, 0.10);
    vec3  high = vec3(0.10, 0.13, 0.20);
    frag_colour = vec4(mix(low, high, band), 1.0);
}
)";

constexpr const char* background_frag_b = R"(#version 460 core
in  vec2 v_uv;
out vec4 frag_colour;
uniform float u_time;
void main() {
    // The other one. Rings instead of bands, and warmer.
    vec2  centred = v_uv - 0.5;
    float ring    = sin(length(centred) * 26.0 - u_time * 1.4) * 0.5 + 0.5;
    vec3  low     = vec3(0.09, 0.06, 0.05);
    vec3  high    = vec3(0.20, 0.13, 0.09);
    frag_colour   = vec4(mix(low, high, ring * ring), 1.0);
}
)";

constexpr const char* background_frag_broken = R"(#version 460 core
in  vec2 v_uv;
out vec4 frag_colour;
void main() {
    frag_colour = vec4(v_uv 1.0);   // deliberately missing a comma
}
)";

struct BgVertex {
    d1::Vec2 position;
};

d1::gfx::Mesh make_fullscreen_quad() {
    // Real vertices in a real buffer rather than gl_VertexID with a constant
    // array, which is the shape of a Zink/NVK driver bug (see assets/shaders/flat.vert).
    const BgVertex vertices[4] = { { { -1.0f, -1.0f } },
                                   { { 1.0f, -1.0f } },
                                   { { 1.0f, 1.0f } },
                                   { { -1.0f, 1.0f } } };
    const std::uint16_t indices[6] = { 0, 1, 2, 2, 3, 0 };

    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec2);

    return d1::gfx::make_mesh(std::span<const BgVertex>(vertices, 4), layout,
                              std::span<const std::uint16_t>(indices, 6));
}

// ------------------------------------------------------------------- state

struct Demo {
    d1::assets::Library* library = nullptr;
    d1::AudioDevice*     device  = nullptr;
    d1::Console*         console = nullptr;
    d1::DebugUI*         debug_ui = nullptr;

    fs::path tiles_file;      // the PNG being watched
    fs::path shader_stem;     // without .vert / .frag
    fs::path beep_file;

    d1::assets::Asset<d1::gfx::Texture2D> tiles;
    d1::assets::Asset<d1::gfx::Shader>    background;
    d1::assets::Asset<d1::render2d::Font> font;
    d1::assets::Asset<d1::audio::Sound>   beep;

    d1::render2d::TextureAtlas sheet;

    // What the sheet was built from. A reload can change a texture's size, and
    // then every uv the atlas computed is wrong - which is the one thing the
    // revision counter exists to let a holder notice.
    std::uint32_t sheet_revision = 0;

    d1::audio::VoiceId voice = 0;

    bool  alt_palette   = false;
    bool  alt_shader    = false;
    float beep_hz       = 220.0f;
    float flash         = 0.0f;      // seconds of highlight left after a reload
    int   reloads       = 0;
    std::string last_event = "nothing yet";

    void note(std::string text) {
        last_event = std::move(text);
        d1::log_info("{}", last_event);
    }
};

// Rebuilds the atlas when the texture behind it has changed. This is the whole
// job of the revision counter, and it is two lines: remember what you built
// from, compare, build again.
void refresh_sheet(Demo& demo) {
    const std::uint32_t revision = demo.library->textures.revision(demo.tiles);
    if (revision == demo.sheet_revision) return;

    const d1::gfx::Texture2D* texture = demo.library->textures.get(demo.tiles);
    if (!texture) {
        demo.sheet = {};
        demo.sheet_revision = 0;
        return;
    }
    demo.sheet          = d1::render2d::TextureAtlas::from_grid(*texture, 32, 32);
    demo.sheet_revision = revision;
}

// ----------------------------------------------------------------- commands

void cmd_swap(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    demo.alt_palette = !demo.alt_palette;
    const fs::path from =
        d1::asset_path(demo.alt_palette ? "textures/blocks_alt.png" : "textures/blocks.png");
    copy_over(from, demo.tiles_file);
    console.print(std::format("copied {} over the watched file; the reload follows within a poll",
                              d1::asset_label(from)));
    demo.note("tile sheet swapped on disk");
}

void cmd_break(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    d1::write_text_file(demo.tiles_file, "this is not a PNG, and it is not supposed to be");
    console.print("wrote nonsense over the tile sheet - the reload will fail and the picture "
                  "should not change");
    demo.note("tile sheet corrupted on disk");
}

void cmd_fix(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    const fs::path from =
        d1::asset_path(demo.alt_palette ? "textures/blocks_alt.png" : "textures/blocks.png");
    copy_over(from, demo.tiles_file);
    console.print("repaired the tile sheet");
    demo.note("tile sheet repaired on disk");
}

void cmd_shader(void* user, int argc, const char* const* argv) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;

    fs::path frag = demo.shader_stem;
    frag += ".frag";

    if (argc > 1 && std::strcmp(argv[1], "broken") == 0) {
        d1::write_text_file(frag, background_frag_broken);
        console.print("wrote a shader that will not compile - the old program stays bound");
        demo.note("background shader broken on disk");
        return;
    }

    demo.alt_shader = !demo.alt_shader;
    d1::write_text_file(frag, demo.alt_shader ? background_frag_b : background_frag_a);
    console.print("rewrote the fragment half; the vertex half was not touched");
    demo.note("background shader rewritten on disk");
}

void cmd_beep(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    demo.beep_hz = demo.beep_hz > 300.0f ? 220.0f : 440.0f;
    write_beep(demo.beep_file, demo.beep_hz, 0.5f);
    console.print(std::format("rewrote the beep at {:.0f} Hz while it is playing", demo.beep_hz));
    demo.note("beep rewritten on disk");
}

void cmd_hold(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    const d1::assets::Asset<d1::gfx::Texture2D> again =
        demo.library->textures.load(demo.tiles_file.generic_string());
    demo.tiles = again;
    refresh_sheet(demo);
    console.print(std::format("holders: {}", demo.library->textures.ref_count(demo.tiles)));
    demo.note("took another hold on the tile sheet");
}

void cmd_drop(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    demo.library->textures.release(demo.tiles);
    const int left = demo.library->textures.ref_count(demo.tiles);
    if (left == 0) {
        demo.sheet          = {};
        demo.sheet_revision = 0;
        console.print("that was the last holder: the texture is freed and the handle is stale");
    } else {
        console.print(std::format("holders: {}", left));
    }
    demo.note("released one hold on the tile sheet");
}

void cmd_reload(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;
    demo.library->textures.reload(demo.tiles);
    demo.library->shaders.reload(demo.background);
    demo.library->fonts.reload(demo.font);
    refresh_sheet(demo);
    console.print("rebuilt everything, whether or not its files changed");
    demo.note("forced a reload of everything");
}

void cmd_stats(void* user, int, const char* const*) {
    Demo&        demo    = *static_cast<Demo*>(user);
    d1::Console& console = *demo.console;

    auto line = [&console](const char* kind, const d1::assets::AssetInfo& info) {
        console.print(std::format("  {:<8} {:<44} holders {}  revision {}  files {}", kind,
                                  info.key.empty() ? "<released>" : std::string(info.key), info.refs,
                                  info.revision, info.watched));
    };

    console.print(std::format("{} reloads so far", demo.reloads));
    demo.library->textures.for_each([&](d1::assets::Asset<d1::gfx::Texture2D> a) {
        line("texture", demo.library->textures.info(a));
    });
    demo.library->shaders.for_each(
        [&](d1::assets::Asset<d1::gfx::Shader> a) { line("shader", demo.library->shaders.info(a)); });
    demo.library->fonts.for_each(
        [&](d1::assets::Asset<d1::render2d::Font> a) { line("font", demo.library->fonts.info(a)); });
    demo.library->sounds.for_each(
        [&](d1::assets::Asset<d1::audio::Sound> a) { line("sound", demo.library->sounds.info(a)); });
    if (!demo.library->textures.get(demo.tiles)) {
        console.print("  the tile sheet handle is stale - press L to take a hold again");
    }
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Demo&        demo = *static_cast<Demo*>(user);
    d1::DebugUI& ui   = *demo.debug_ui;
    const bool on = argc > 1 ? (std::strcmp(argv[1], "on") == 0) : !ui.visible();
    ui.set_visible(on);
    demo.console->print(on ? "developer panel on" : "developer panel off");
}

void cmd_quit(void* user, int, const char* const*) {
    static_cast<d1::Window*>(user)->request_close();
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 19 assets",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = true,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    d1::DebugUI debug_ui;
    if (!debug_ui.create(window)) return 1;
    debug_ui.set_visible(false);

    d1::render2d::SpriteBatch batch;
    if (!batch.create(4096)) return 1;

    d1::render2d::ShapeRenderer shapes;
    if (!shapes.create()) return 1;

    d1::render2d::GlyphAtlas glyphs;
    if (!glyphs.create(1024)) return 1;

    const d1::gfx::Mesh quad = make_fullscreen_quad();

    // ---- the copies this example is allowed to overwrite ----
    Demo demo;
    const fs::path dir = live_dir();
    demo.tiles_file  = dir / "live_blocks.png";
    demo.shader_stem = dir / "live_background";
    demo.beep_file   = dir / "live_beep.wav";

    if (!copy_over(d1::asset_path("textures/blocks.png"), demo.tiles_file)) return 1;
    {
        fs::path vert = demo.shader_stem;
        fs::path frag = demo.shader_stem;
        vert += ".vert";
        frag += ".frag";
        d1::write_text_file(vert, background_vert);
        d1::write_text_file(frag, background_frag_a);
    }
    write_beep(demo.beep_file, demo.beep_hz, 0.5f);
    d1::log_info("the files being watched are in {}", dir.string());

    // ---- the library ----
    d1::assets::Library library;
    demo.library = &library;

    d1::AudioDevice device;
    if (device.ok()) {
        library.set_audio_device(&device);
        demo.device = &device;
    } else {
        d1::log_warn("no audio device, so the sound registry stays without a loader - which is "
                     "exactly what it does when nobody has told it about a device");
    }

    // Pixel art, so no smoothing between texels and no tiling past the edges.
    // Read at load time, which is why it is set before anything is loaded.
    library.texture_options.min_filter = d1::gfx::Filter::Nearest;
    library.texture_options.mag_filter = d1::gfx::Filter::Nearest;
    library.texture_options.wrap_s     = d1::gfx::Wrap::ClampToEdge;
    library.texture_options.wrap_t     = d1::gfx::Wrap::ClampToEdge;

    // An absolute key, because this file is outside the asset root. The font
    // below is the ordinary case - a name relative to assets/.
    demo.tiles      = library.textures.load(demo.tiles_file.generic_string());
    demo.background = library.shaders.load(demo.shader_stem.generic_string());
    demo.font       = library.fonts.load("fonts/DroidSans.ttf");
    if (device.ok()) demo.beep = library.sounds.load(demo.beep_file.generic_string());

    if (!demo.tiles.valid() || !demo.background.valid() || !demo.font.valid()) {
        d1::log_error("an asset the example cannot do without did not load");
        return 1;
    }
    refresh_sheet(demo);

    if (const d1::audio::Sound* sound = library.sounds.get(demo.beep)) {
        demo.voice = device.play(*sound, { .volume = 0.25f, .loop = true });
    }

    // ---- input and the console ----
    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("swap", d1::Key::R);
    actions.bind("break", d1::Key::B);
    actions.bind("fix", d1::Key::F);
    actions.bind("shader", d1::Key::S);
    actions.bind("beep", d1::Key::M);
    actions.bind("hold", d1::Key::L);
    actions.bind("drop", d1::Key::U);
    actions.bind("reload", d1::Key::F5);
    actions.bind("panel", d1::Key::F1);
    actions.bind("quit", d1::Key::Q);

    d1::Console console;
    demo.console  = &console;
    demo.debug_ui = &debug_ui;
    console.add_command("swap", "swap - copy the other palette over the watched file", &cmd_swap,
                        &demo);
    console.add_command("break", "break - write nonsense over it; the reload should fail",
                        &cmd_break, &demo);
    console.add_command("fix", "fix - put a real PNG back", &cmd_fix, &demo);
    console.add_command("shader", "shader [broken] - rewrite the background's fragment half",
                        &cmd_shader, &demo);
    console.add_command("beep", "beep - rewrite the WAV while it is playing", &cmd_beep, &demo);
    console.add_command("hold", "hold - load the tile sheet again, one more holder", &cmd_hold,
                        &demo);
    console.add_command("drop", "drop - release one hold", &cmd_drop, &demo);
    console.add_command("reload", "reload - rebuild everything whether or not it changed",
                        &cmd_reload, &demo);
    console.add_command("stats", "stats - what the library is holding", &cmd_stats, &demo);
    console.add_command("panel", "panel [on|off] - the ImGui developer panel", &cmd_panel,
                        &demo);
    console.add_command("quit", "quit - close the example", &cmd_quit, &window);
    console.set_echo_to_log(true);
    console.print("'swap' then 'break' is the point of this step in two commands.");

    d1::TerminalInput terminal;
    terminal.create();

    d1::log_info("controls:  R swap | B corrupt | F repair | S shader | M beep");
    d1::log_info("           L hold | U release | F5 reload all | F1 panel | Q quit");

    d1::FrameTimer timer;
    double         elapsed = 0.0;

    while (!window.should_close()) {
        input.begin_frame();
        window.poll_events(input);
        timer.begin_frame();

        std::string typed;
        while (terminal.poll_line(typed)) console.run(typed);

        const float dt     = static_cast<float>(timer.delta());
        const float width  = static_cast<float>(window.width());
        const float height = static_cast<float>(window.height());
        elapsed += timer.delta();

        debug_ui.begin();

        if (actions.pressed(input, "panel")) debug_ui.toggle_visible();
        if (!debug_ui.wants_keyboard()) {
            if (actions.pressed(input, "quit")) window.request_close();
            if (actions.pressed(input, "swap")) console.run("swap");
            if (actions.pressed(input, "break")) console.run("break");
            if (actions.pressed(input, "fix")) console.run("fix");
            if (actions.pressed(input, "shader")) console.run("shader");
            if (actions.pressed(input, "beep")) console.run("beep");
            if (actions.pressed(input, "hold")) console.run("hold");
            if (actions.pressed(input, "drop")) console.run("drop");
            if (actions.pressed(input, "reload")) console.run("reload");
        }

        // ---- the one call that hot reload actually is ----
        const int reloaded = library.reload_changed();
        if (reloaded > 0) {
            demo.reloads += reloaded;
            demo.flash = 0.6f;
            demo.note(std::format("{} asset{} rebuilt from disk", reloaded,
                                  reloaded == 1 ? "" : "s"));

            // A sound that was replaced was stopped by the registry's retire
            // function on the way out, so the voice is gone and is started
            // again here. This is the game's job, not the engine's: only the
            // game knows whether a sound that was playing should still be.
            if (device.ok()) {
                if (const d1::audio::Sound* sound = library.sounds.get(demo.beep)) {
                    if (!device.is_playing(demo.voice)) {
                        demo.voice = device.play(*sound, { .volume = 0.25f, .loop = true });
                    }
                }
            }
        }
        demo.flash = demo.flash > dt ? demo.flash - dt : 0.0f;
        refresh_sheet(demo);

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.05f, 0.06f, 0.08f });

        // ---- the background, drawn by a shader that can be edited ----
        if (d1::gfx::Shader* shader = library.shaders.get(demo.background)) {
            d1::gfx::apply(d1::gfx::RenderState{ .depth_test  = d1::gfx::DepthTest::Off,
                                                 .depth_write = false });
            shader->bind();
            shader->set("u_time", static_cast<float>(elapsed));
            quad.draw();
        }

        const d1::Mat4 view = d1::ortho_2d(width, height);

        // ---- the tiles ----
        const d1::render2d::Font* font = library.fonts.get(demo.font);
        const float               left = 56.0f;
        const float               top  = 96.0f;
        const float               cell = 104.0f;

        if (demo.sheet.count() > 0) {
            for (int i = 0; i < demo.sheet.count(); ++i) {
                const float x = left + static_cast<float>(i % 4) * cell;
                const float y = top + static_cast<float>(i / 4) * cell;
                batch.draw({ .texture = demo.sheet.texture(),
                             .centre  = { x + cell * 0.5f, y + cell * 0.5f },
                             .size    = { cell - 10.0f, cell - 10.0f },
                             .uv_rect = demo.sheet.uv(i),
                             .layer   = 1 });
            }
        }

        // ---- the panel of what the library is holding ----
        if (font) {
            d1::render2d::TextStyle style{ .font = font, .pixel_height = 15.0f, .layer = 5 };
            d1::render2d::TextStyle dim = style;
            dim.colour = { 0.62f, 0.66f, 0.74f, 1.0f };

            float       y     = top - 40.0f;
            const float panel = 520.0f;

            d1::render2d::draw_text(batch, glyphs, style, { panel, y }, "what the library holds");
            y += 30.0f;

            auto row = [&](const char* kind, const d1::assets::AssetInfo& info, bool live) {
                d1::render2d::TextStyle s = live ? style : dim;
                std::string             key(info.key);
                if (key.empty()) key = "<released>";
                // Only the last part of a long absolute path is worth reading.
                const size_t slash = key.rfind('/');
                if (slash != std::string::npos && key.size() > 34) key = "..." + key.substr(slash);

                // Three draws at fixed x rather than one padded string: the
                // font is proportional, so padding with spaces lines nothing
                // up. Columns are positions, not character counts.
                d1::render2d::draw_text(batch, glyphs, s, { panel, y }, kind);
                d1::render2d::draw_text(batch, glyphs, s, { panel + 64.0f, y }, key);
                d1::render2d::draw_text(batch, glyphs, s, { panel + 330.0f, y },
                                        std::format("x{}", info.refs));
                d1::render2d::draw_text(batch, glyphs, s, { panel + 372.0f, y },
                                        std::format("rev {}", info.revision));
                d1::render2d::draw_text(batch, glyphs, s, { panel + 440.0f, y },
                                        std::format("files {}", info.watched));
                y += 22.0f;
            };

            library.textures.for_each([&](d1::assets::Asset<d1::gfx::Texture2D> a) {
                row("texture", library.textures.info(a), true);
            });
            library.shaders.for_each([&](d1::assets::Asset<d1::gfx::Shader> a) {
                row("shader", library.shaders.info(a), true);
            });
            library.fonts.for_each([&](d1::assets::Asset<d1::render2d::Font> a) {
                row("font", library.fonts.info(a), true);
            });
            library.sounds.for_each([&](d1::assets::Asset<d1::audio::Sound> a) {
                row("sound", library.sounds.info(a), true);
            });

            y += 16.0f;
            if (!library.textures.get(demo.tiles)) {
                d1::render2d::TextStyle warn = style;
                warn.colour = { 0.95f, 0.55f, 0.35f, 1.0f };
                d1::render2d::draw_text(batch, glyphs, warn, { panel, y },
                                        "the tile sheet has no holders left, so it was freed\n"
                                        "and this handle is stale. L takes a hold again.");
                y += 50.0f;
            }

            d1::render2d::draw_text(batch, glyphs, dim, { panel, y },
                                    std::format("{} reloads   last: {}", demo.reloads,
                                                demo.last_event));

            d1::render2d::TextStyle help = dim;
            help.pixel_height = 14.0f;
            d1::render2d::draw_text(
                batch, glyphs, help, { left, height - 84.0f },
                "R swap the sheet    B corrupt it    F repair it    S rewrite the shader\n"
                "M re-pitch the beep    L hold    U release    F5 reload all    Q quit");
        }

        // ---- a border that lights up when something was rebuilt ----
        if (demo.flash > 0.0f) {
            const float alpha = demo.flash / 0.6f;
            shapes.rect({ width * 0.5f, height * 0.5f }, { width - 6.0f, height - 6.0f },
                        { .colour = { 0.45f, 0.85f, 0.55f, alpha }, .layer = 9, .stroke = 4.0f });
        }

        batch.flush(view);
        shapes.flush(view, window.width(), window.height());

        if (debug_ui.visible()) {
            ImGui::Begin("assets");
            ImGui::Text("%d reloads", demo.reloads);
            ImGui::Text("textures %zu  shaders %zu  fonts %zu  sounds %zu", library.textures.size(),
                        library.shaders.size(), library.fonts.size(), library.sounds.size());
            ImGui::Separator();
            ImGui::TextWrapped("%s", demo.last_event.c_str());
            ImGui::Separator();
            ImGui::TextWrapped("watched files live in %s", dir.string().c_str());
            ImGui::End();
        }

        debug_ui.end();
        window.swap();
    }

    // Sounds go before the device does, because stopping one needs it. This is
    // the ordering library.clear() exists for.
    library.clear();
    return 0;
}
