// examples/11_sprites/main.cpp
//
// Step 11 - sprite batching, and the one key that shows why it matters.
//
// Thousands of sprites drift and spin. The panel shows two numbers: how many
// sprites were drawn, and how many draw calls it took. Press **A** and watch
// the second number change by four orders of magnitude while the picture on
// screen stays exactly the same.
//
// That is the whole point of the step. With the atlas on, every sprite here -
// the field, the showcase, even the dark backdrop behind it - comes out of one
// 128x128 texture, so the entire frame is **one draw call**. With it off, the
// same images are sixteen separate textures and a batch ends every time the
// next sprite wants a different one, which at random assignment is almost
// every sprite. Measured while building this: 20,000 sprites in one call take
// 0.22 ms, and one call each with a texture bind between them take 12.7 ms.
// You do not need the numbers; the frame rate says it.
//
// **I** toggles the half-texel inset, and the two magnified sprites at the
// bottom right are there to show what it is for. Inset off, and the right-hand
// edge of the red one takes on its neighbour's green - because the exact edge
// of a cell is the boundary *between* two texels, and a linear sample of a
// boundary is half of each.
//
// The stripe is **half a texel wide**, always, whatever the magnification.
// Measured by reading the pixels back off the GPU: on a 256-pixel quad of a
// 32-pixel cell, the last four columns are contaminated and the final column
// comes out 44% the neighbour's colour; with the inset on, there is not one
// green pixel anywhere in the quad. So look closely rather than expecting a
// band - and note what half a texel means at 1:1, where it is the single edge
// pixel of every tile coming out nearly half wrong. That is the seam that
// makes a tilemap look broken and sends you looking at the wrong code.
//
// **L** swaps the layers of the two overlapping discs on the stage. Nothing
// about their positions changes, only which number they carry, and they trade
// places front to back. That is the whole of the ordering rule: layer first,
// and within a layer the order they were queued.
//
// Controls:  A atlas | I inset | R rotation | L swap layers | [ ] fewer/more
//            F1 panel | Esc quit
//
// The console works here and in the terminal you launched from, so this can be
// driven with nobody in front of the window:
//
//     printf 'atlas off\nstats\natlas on\nstats\nquit\n' | ./11_sprites
//
// which is how the draw-call claims above were checked.

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/core/random.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "d1/math/scalar.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/texture_atlas.h"

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// ------------------------------------------------------------- the sheet
//
// There is no image loading yet - that is stb_image at step 19 - so the sprite
// sheet is drawn here in code. It is a 4x4 grid of 32x32 cells: fifteen shapes
// on strong flat colours, and cell 15 left solid white so that a tinted
// backdrop can come out of the same texture as everything else. That last one
// is not a trick, it is the lesson: an atlas only collapses a frame to one
// draw call if *everything* drawn is in it.

constexpr int cell_size  = 32;
constexpr int sheet_cells = 4;   // 4x4
constexpr int sheet_size = cell_size * sheet_cells;
constexpr int cell_count = sheet_cells * sheet_cells;

std::uint32_t rgba(int r, int g, int b, int a = 255) {
    return static_cast<std::uint32_t>(r) | static_cast<std::uint32_t>(g) << 8
         | static_cast<std::uint32_t>(b) << 16 | static_cast<std::uint32_t>(a) << 24;
}

// Strong, well separated colours, so that a bled edge is obviously the
// neighbour's colour and not a shading artefact.
std::uint32_t cell_colour(int index) {
    static const std::uint32_t palette[cell_count] = {
        rgba(232, 74, 74),   rgba(74, 232, 120),  rgba(74, 150, 232), rgba(232, 200, 74),
        rgba(200, 74, 232),  rgba(74, 232, 232),  rgba(232, 130, 60), rgba(140, 232, 74),
        rgba(100, 100, 240), rgba(240, 120, 180), rgba(60, 200, 160), rgba(200, 160, 90),
        rgba(160, 90, 200),  rgba(90, 200, 200),  rgba(220, 220, 120), rgba(255, 255, 255),
    };
    return palette[index % cell_count];
}

// One of four shapes per cell, so the sprites are distinguishable at a glance
// without needing an artist. `inside` answers "is this pixel part of the
// shape", in cell-local coordinates.
bool shape_covers(int shape, float x, float y) {
    // Centred, in -1..1, so the shapes are written once and scale themselves.
    const float u = (x / static_cast<float>(cell_size)) * 2.0f - 1.0f;
    const float v = (y / static_cast<float>(cell_size)) * 2.0f - 1.0f;

    switch (shape) {
        case 0: return u * u + v * v < 0.55f;                       // disc
        case 1: {                                                   // ring
            const float r = u * u + v * v;
            return r < 0.62f && r > 0.26f;
        }
        case 2: return std::fabs(u) + std::fabs(v) < 0.82f;         // diamond
        default: {
            // A triangle pointing right, and the only asymmetric shape in the
            // sheet - which is the whole reason it is here. The first version
            // of this example used a cross for the flip_x demonstration, and
            // a mirrored cross is a cross, so the flip appeared to do nothing.
            if (u < -0.6f || u > 0.7f) return false;
            return std::fabs(v) < 0.75f * (0.7f - u) / 1.3f;
        }
    }
}

// The whole sheet, as tightly packed RGBA8 rows from the top down - which is
// the order Texture2D uploads and therefore the order the atlas describes.
std::vector<std::uint32_t> sheet_pixels() {
    std::vector<std::uint32_t> pixels(static_cast<size_t>(sheet_size) * sheet_size);

    for (int cell = 0; cell < cell_count; ++cell) {
        const int origin_x = (cell % sheet_cells) * cell_size;
        const int origin_y = (cell / sheet_cells) * cell_size;
        const std::uint32_t base = cell_colour(cell);

        for (int y = 0; y < cell_size; ++y) {
            for (int x = 0; x < cell_size; ++x) {
                // Flat to the very edge on purpose. A cell that faded out at
                // its border would hide the bleeding this example exists to
                // show.
                std::uint32_t colour = base;
                if (cell != cell_count - 1 && shape_covers(cell % 4, float(x) + 0.5f,
                                                           float(y) + 0.5f)) {
                    colour = rgba(250, 250, 250);
                }
                const size_t index = static_cast<size_t>(origin_y + y) * sheet_size
                                   + static_cast<size_t>(origin_x + x);
                pixels[index] = colour;
            }
        }
    }
    return pixels;
}

// The same cells again, one texture each. This is the *unbatched* half of the
// comparison: identical pixels, sixteen GL objects, and a draw call every time
// the next sprite wants a different one.
std::vector<std::uint32_t> cell_pixels(const std::vector<std::uint32_t>& sheet, int cell) {
    std::vector<std::uint32_t> out(static_cast<size_t>(cell_size) * cell_size);
    const int origin_x = (cell % sheet_cells) * cell_size;
    const int origin_y = (cell / sheet_cells) * cell_size;

    for (int y = 0; y < cell_size; ++y) {
        for (int x = 0; x < cell_size; ++x) {
            out[static_cast<size_t>(y) * cell_size + static_cast<size_t>(x)] =
                sheet[static_cast<size_t>(origin_y + y) * sheet_size
                      + static_cast<size_t>(origin_x + x)];
        }
    }
    return out;
}

// ------------------------------------------------------------- the field

struct Drifter {
    d1::Vec2 position{};
    d1::Vec2 velocity{};
    float    spin     = 0.0f;
    float    angle    = 0.0f;
    int      cell     = 0;
    d1::Vec4 tint{ 1.0f, 1.0f, 1.0f, 1.0f };
    float    size = 12.0f;
};

std::vector<Drifter> make_field(int count, float width, float height) {
    d1::Random           rng(20260915);
    std::vector<Drifter> field(static_cast<size_t>(count));
    for (Drifter& d : field) {
        d.position = { rng.range(0.0f, width), rng.range(0.0f, height) };
        d.velocity = { rng.range(-60.0f, 60.0f), rng.range(-60.0f, 60.0f) };
        d.spin     = rng.range(-2.0f, 2.0f);
        d.angle    = rng.range(0.0f, d1::tau);
        d.cell     = rng.range_int(0, cell_count - 2);   // not the white cell
        d.size     = rng.range(8.0f, 18.0f);
        // Left mostly white so the sheet's own colours come through; a few are
        // tinted and faded to show that the vertex colour multiplies.
        if (rng.chance(0.25f)) {
            d.tint = { rng.range(0.4f, 1.0f), rng.range(0.4f, 1.0f), rng.range(0.4f, 1.0f),
                       rng.range(0.35f, 1.0f) };
        }
    }
    return field;
}

// ------------------------------------------------------ what the panel edits

struct Tweak {
    int   sprite_count   = 4000;
    bool  use_atlas      = true;
    bool  use_inset      = true;
    bool  rotate         = true;
    bool  swap_layers    = false;
    float speed          = 1.0f;

    // Read back out of the batch after each flush, so the panel and the
    // console are reporting what actually happened rather than what was asked
    // for.
    size_t draw_calls = 0;
    size_t sprites    = 0;
    double flush_ms   = 0.0;
};

struct Commands {
    Tweak*       tweak   = nullptr;
    d1::Console* console = nullptr;
    d1::Window*  window  = nullptr;
    d1::DebugUI* ui      = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

void cmd_sprites(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc >= 2) {
        c.tweak->sprite_count = static_cast<int>(d1::clamp(float(std::atoi(argv[1])), 0.0f,
                                                           40000.0f));
    }
    c.console->print(std::format("sprites {}", c.tweak->sprite_count));
}

void cmd_atlas(void* user, int argc, const char* const* argv) {
    Commands& c      = *static_cast<Commands*>(user);
    c.tweak->use_atlas = argc >= 2 ? parse_switch(argv[1], c.tweak->use_atlas)
                                   : !c.tweak->use_atlas;
    c.console->print(std::format("atlas {} - one texture for everything, or {} of them",
                                 c.tweak->use_atlas ? "on" : "off", cell_count));
}

void cmd_inset(void* user, int argc, const char* const* argv) {
    Commands& c        = *static_cast<Commands*>(user);
    c.tweak->use_inset = argc >= 2 ? parse_switch(argv[1], c.tweak->use_inset)
                                   : !c.tweak->use_inset;
    c.console->print(std::format("half-texel inset {}", c.tweak->use_inset ? "on" : "off"));
}

void cmd_rotate(void* user, int argc, const char* const* argv) {
    Commands& c     = *static_cast<Commands*>(user);
    c.tweak->rotate = argc >= 2 ? parse_switch(argv[1], c.tweak->rotate) : !c.tweak->rotate;
    c.console->print(std::format("rotation {}", c.tweak->rotate ? "on" : "off"));
}

void cmd_layers(void* user, int, const char* const*) {
    Commands& c          = *static_cast<Commands*>(user);
    c.tweak->swap_layers = !c.tweak->swap_layers;
    c.console->print(std::format("the {} disc is now in front",
                                 c.tweak->swap_layers ? "blue" : "red"));
}

// The one command a scripted run needs: everything the panel shows, as text.
void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    const double per_call = c.tweak->draw_calls > 0
                              ? double(c.tweak->sprites) / double(c.tweak->draw_calls)
                              : 0.0;
    c.console->print(std::format("{} sprites in {} draw calls ({:.0f} per call), flush {:.3f} ms, "
                                 "atlas {}",
                                 c.tweak->sprites, c.tweak->draw_calls, per_call,
                                 c.tweak->flush_ms, c.tweak->use_atlas ? "on" : "off"));
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Commands& c   = *static_cast<Commands*>(user);
    const bool on = argc >= 2 ? parse_switch(argv[1], c.ui->visible()) : !c.ui->visible();
    c.ui->set_visible(on);
    c.console->print(std::format("debug panel {}", on ? "shown" : "hidden"));
}

void cmd_quit(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print("closing");
    c.window->request_close();
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 11 sprites",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = false,   // so the frame rate can say something
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();
    d1::gfx::enable_reversed_z();

    d1::DebugUI ui;
    if (!ui.create(window)) return 1;

    d1::render2d::SpriteBatch batch;
    if (!batch.create()) return 1;

    // ---- the textures, and the two ways of reaching the same pixels ----
    const std::vector<std::uint32_t> pixels = sheet_pixels();
    const d1::gfx::Texture2D         sheet  = d1::gfx::Texture2D::from_pixels(
        { .width  = sheet_size,
          .height = sheet_size,
          .format = d1::gfx::TextureFormat::RGBA8,
          // Linear, because that is what makes the inset matter. With
          // Filter::Nearest there is no averaging and nothing bleeds - which
          // is a real answer for pixel art, and not the one being shown here.
          .min_filter = d1::gfx::Filter::Linear,
          .mag_filter = d1::gfx::Filter::Linear,
          .wrap_s     = d1::gfx::Wrap::ClampToEdge,
          .wrap_t     = d1::gfx::Wrap::ClampToEdge },
        pixels.data());

    std::vector<d1::gfx::Texture2D> singles;
    singles.reserve(cell_count);
    for (int cell = 0; cell < cell_count; ++cell) {
        const std::vector<std::uint32_t> one = cell_pixels(pixels, cell);
        singles.push_back(d1::gfx::Texture2D::from_pixels(
            { .width      = cell_size,
              .height     = cell_size,
              .format     = d1::gfx::TextureFormat::RGBA8,
              .min_filter = d1::gfx::Filter::Linear,
              .mag_filter = d1::gfx::Filter::Linear,
              .wrap_s     = d1::gfx::Wrap::ClampToEdge,
              .wrap_t     = d1::gfx::Wrap::ClampToEdge },
            one.data()));
    }

    const d1::render2d::TextureAtlas atlas =
        d1::render2d::TextureAtlas::from_grid(sheet, cell_size, cell_size);
    d1::log_info("atlas: {} cells, {}x{}", atlas.count(), atlas.columns(), atlas.rows());

    // ---- input ----
    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("toggle_atlas", d1::Key::A);
    actions.bind("toggle_inset", d1::Key::I);
    actions.bind("toggle_rotate", d1::Key::R);
    actions.bind("swap_layers", d1::Key::L);
    actions.bind("fewer", d1::Key::LeftBracket);
    actions.bind("more", d1::Key::RightBracket);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::log_info("controls:  A atlas on/off | I half-texel inset | R rotation | L swap layers");
    d1::log_info("           [ ] fewer/more sprites | F1 panel | Esc quit");
    d1::log_info("press A and watch the draw call count, not the picture");

    Tweak    tweak;
    Commands commands;

    d1::Console console;
    commands.tweak   = &tweak;
    commands.console = &console;
    commands.window  = &window;
    commands.ui      = &ui;

    console.add_command("sprites", "sprites [n] - how many to draw", &cmd_sprites, &commands);
    console.add_command("atlas", "atlas [on|off] - one texture or sixteen", &cmd_atlas,
                        &commands);
    console.add_command("inset", "inset [on|off] - the half-texel inset", &cmd_inset, &commands);
    console.add_command("rotate", "rotate [on|off] - spin the sprites", &cmd_rotate, &commands);
    console.add_command("layers", "layers - swap the two discs front to back", &cmd_layers,
                        &commands);
    console.add_command("stats", "stats - sprites, draw calls and flush time", &cmd_stats,
                        &commands);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("'atlas off' then 'stats' is the whole point of this example.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::Profiler profiler;
    d1::FrameTimer timer;

    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    std::vector<Drifter> field = make_field(tweak.sprite_count, float(window.width()),
                                            float(window.height()));
    int built_for = tweak.sprite_count;

    ui.set_visible(false);

    while (!window.should_close()) {
        profiler.begin_frame();
        {
            D1_PROFILE(profiler, "events");
            input.begin_frame();
            window.poll_events(input);
            timer.begin_frame();
            std::string typed;
            while (terminal.poll_line(typed)) console.run(typed);
        }

        const float dt     = static_cast<float>(timer.delta());
        const float width  = static_cast<float>(window.width());
        const float height = static_cast<float>(window.height());
        frame_ms[static_cast<size_t>(frame_cursor)] = dt * 1000.0f;
        frame_cursor = (frame_cursor + 1) % static_cast<int>(frame_ms.size());

        ui.begin();

        // ---- keys ----
        if (actions.pressed(input, "quit")) window.request_close();
        if (actions.pressed(input, "toggle_debug_ui")) ui.toggle_visible();
        if (!ui.wants_keyboard()) {
            if (actions.pressed(input, "toggle_atlas")) {
                tweak.use_atlas = !tweak.use_atlas;
                d1::log_info("atlas {} - the picture should not change", tweak.use_atlas ? "on"
                                                                                        : "off");
            }
            if (actions.pressed(input, "toggle_inset")) {
                tweak.use_inset = !tweak.use_inset;
                d1::log_info("half-texel inset {} - look at the magnified pair",
                             tweak.use_inset ? "on" : "off");
            }
            if (actions.pressed(input, "toggle_rotate")) tweak.rotate = !tweak.rotate;
            if (actions.pressed(input, "swap_layers")) {
                tweak.swap_layers = !tweak.swap_layers;
                d1::log_info("the {} disc is now in front", tweak.swap_layers ? "blue" : "red");
            }
            if (actions.pressed(input, "more")) tweak.sprite_count *= 2;
            if (actions.pressed(input, "fewer")) tweak.sprite_count /= 2;
            tweak.sprite_count = static_cast<int>(
                d1::clamp(float(tweak.sprite_count), 0.0f, 40000.0f));
        }

        if (tweak.sprite_count != built_for) {
            field     = make_field(tweak.sprite_count, width, height);
            built_for = tweak.sprite_count;
        }

        // ---- move the field ----
        {
            D1_PROFILE(profiler, "field");
            for (Drifter& d : field) {
                d.position.x += d.velocity.x * dt * tweak.speed;
                d.position.y += d.velocity.y * dt * tweak.speed;
                if (d.position.x < 0.0f || d.position.x > width) d.velocity.x = -d.velocity.x;
                if (d.position.y < 0.0f || d.position.y > height) d.velocity.y = -d.velocity.y;
                d.position.x = d1::clamp(d.position.x, 0.0f, width);
                d.position.y = d1::clamp(d.position.y, 0.0f, height);
                if (tweak.rotate) d.angle += d.spin * dt;
            }
        }

        // ---- queue everything ----
        //
        // One helper, so that every sprite below goes through the same choice
        // of texture and uv. That choice is the only difference between the
        // batched and unbatched cases: identical pixels, identical geometry,
        // identical order.
        const auto texture_for = [&](int cell) {
            return tweak.use_atlas ? atlas.texture() : &singles[static_cast<size_t>(cell)];
        };
        const auto uv_for = [&](int cell) {
            if (!tweak.use_atlas) return d1::Vec4{ 0.0f, 0.0f, 1.0f, 1.0f };
            return tweak.use_inset ? atlas.uv(cell) : atlas.uv_exact(cell);
        };

        {
            D1_PROFILE(profiler, "queue");
            for (const Drifter& d : field) {
                batch.draw({ .texture  = texture_for(d.cell),
                             .centre   = d.position,
                             .size     = { d.size, d.size },
                             .uv_rect  = uv_for(d.cell),
                             .colour   = d.tint,
                             .rotation = tweak.rotate ? d.angle : 0.0f,
                             .layer    = 0 });
            }

            // ---- the stage: a backdrop out of the same sheet ----
            //
            // Cell 15 is solid white, so a dark panel is that cell tinted. It
            // is in the atlas, so it does not cost a draw call - which is the
            // point: an atlas only collapses a frame if everything is in it.
            const d1::Vec2 stage_centre{ 220.0f, height - 150.0f };
            batch.draw({ .texture = texture_for(cell_count - 1),
                         .centre  = stage_centre,
                         .size    = { 380.0f, 240.0f },
                         .uv_rect = uv_for(cell_count - 1),
                         .colour  = { 0.04f, 0.05f, 0.09f, 0.88f },
                         .layer   = 5 });

            // Two overlapping discs. L swaps *only* their layer numbers.
            const int red_layer  = tweak.swap_layers ? 6 : 7;
            const int blue_layer = tweak.swap_layers ? 7 : 6;
            batch.draw({ .texture = texture_for(0),
                         .centre  = { stage_centre.x - 40.0f, stage_centre.y - 40.0f },
                         .size    = { 130.0f, 130.0f },
                         .uv_rect = uv_for(0),
                         .layer   = red_layer });
            batch.draw({ .texture = texture_for(2),
                         .centre  = { stage_centre.x + 40.0f, stage_centre.y - 40.0f },
                         .size    = { 130.0f, 130.0f },
                         .uv_rect = uv_for(2),
                         .layer   = blue_layer });

            // A row showing what a Sprite can carry: plain, tinted, faded,
            // flipped, and turned.
            for (int i = 0; i < 5; ++i) {
                d1::render2d::Sprite sprite;
                sprite.texture = texture_for(3);
                sprite.centre  = { stage_centre.x - 150.0f + float(i) * 75.0f,
                                   stage_centre.y + 70.0f };
                sprite.size    = { 60.0f, 60.0f };
                sprite.uv_rect = uv_for(3);
                sprite.layer   = 8;
                switch (i) {
                    case 1: sprite.colour = { 1.0f, 0.5f, 0.2f, 1.0f }; break;
                    case 2: sprite.colour = { 1.0f, 1.0f, 1.0f, 0.35f }; break;
                    case 3: sprite.flip_x = true; break;
                    case 4: sprite.rotation = float(timer.total()); break;
                    default: break;
                }
                batch.draw(sprite);
            }

            // ---- the magnified pair, which is what I is for ----
            //
            // Cells 0 and 1 are neighbours in the sheet, so the red one's
            // right edge is where cell 1's green would bleed in. Blown up
            // about eight times, half a texel is four screen pixels - thin,
            // which is the point: this is a defect you have to know to look
            // for, and the reason uv() insets by default.
            for (int i = 0; i < 2; ++i) {
                batch.draw({ .texture = texture_for(i),
                             .centre  = { width - 420.0f + float(i) * 260.0f, height - 170.0f },
                             .size    = { 250.0f, 250.0f },
                             .uv_rect = uv_for(i),
                             .layer   = 9 });
            }
        }

        // ---- draw ----
        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.06f, 0.07f, 0.10f });

        {
            D1_PROFILE(profiler, "flush");
            const double before = d1::now_seconds();
            batch.flush(d1::ortho_2d(width, height));
            tweak.flush_ms = (d1::now_seconds() - before) * 1000.0;
        }
        tweak.draw_calls = batch.last_draw_calls();
        tweak.sprites    = batch.last_sprites();

        // ---- the panel ----
        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(520, 460), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Sprites")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("what batching bought");
                    ImGui::Text("sprites drawn   %zu", tweak.sprites);
                    ImGui::Text("draw calls      %zu", tweak.draw_calls);
                    const double per_call =
                        tweak.draw_calls > 0 ? double(tweak.sprites) / double(tweak.draw_calls)
                                             : 0.0;
                    ImGui::Text("per draw call   %.0f", per_call);
                    ImGui::Text("flush           %.3f ms", tweak.flush_ms);
                    ImGui::Text("batch capacity  %zu sprites", batch.capacity());

                    ImGui::SeparatorText("the toggles");
                    ImGui::Checkbox("one atlas (A)", &tweak.use_atlas);
                    ImGui::SameLine();
                    ImGui::TextDisabled("(off: %d textures)", cell_count);
                    ImGui::Checkbox("half-texel inset (I)", &tweak.use_inset);
                    ImGui::Checkbox("rotation (R)", &tweak.rotate);
                    if (ImGui::Button("swap the two discs (L)")) {
                        tweak.swap_layers = !tweak.swap_layers;
                    }
                    ImGui::SliderInt("sprites", &tweak.sprite_count, 0, 40000);
                    ImGui::SliderFloat("speed", &tweak.speed, 0.0f, 3.0f, "%.2fx");

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Console")) {
                    static d1::ConsoleWindow console_window;
                    console_window.draw_contents(console);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Profiler")) {
                    static d1::ProfilerWindow profiler_window;
                    profiler_window.draw_contents(profiler);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::End();
        }

        d1::fps_overlay(timer.fps(), static_cast<double>(dt) * 1000.0);

        {
            D1_PROFILE(profiler, "imgui render");
            ui.end();
        }
        {
            D1_PROFILE(profiler, "swap");
            window.swap();
        }
        profiler.end_frame();
    }

    ui.destroy();
    return 0;
}
