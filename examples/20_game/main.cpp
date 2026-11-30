// examples/20_game/main.cpp
//
// Steps 20a and 20b - the loop, the stack of screens that runs on it, and the
// two kinds of file a game keeps.
//
// **Look at main() first.** It is five lines. Every other example in this
// repository opens with a median of 85 before its first frame — a window and
// its check, the GL info, the debug output, a frame timer, an action map, a
// console, a terminal reader, a developer UI, a ring buffer of frame times —
// and all of that is now one `App`. That measurement is what this step exists
// for, and it is the first thing this file is meant to show.
//
// **The second thing is the pause menu**, which is why screens are a stack and
// not a pointer. Press Escape while playing: the world stops moving and stays
// on screen, with the menu over it. Neither scene knows the other exists. The
// pause scene sets one flag — `draw_below` — and leaves `update_below` alone,
// and that pair of words *is* what "paused" means.
//
// **The third is what `alpha` is for.** The boxes move in fixed 60 Hz steps and
// are drawn between them, interpolated. Press I to switch that off and they
// judder, because the screen is not refreshing at exactly the simulation rate
// and never will be. It is the same point `06_input` made about a fixed
// timestep, made again where a game would actually meet it.
//
// The font comes through step 19's asset library, so the two steps are shown
// working together rather than separately: one `Library`, one `reload_changed()`
// in the game scene's update, and the text hot-reloads like anything else.
//
// **Step 20b is the part you can only see by closing the program.** Two files
// are kept in `20_game_data/` beside wherever this was launched from, and they
// are deliberately different from each other:
//
//   - `settings.cfg` is a **config**: a person opens it. Change the window
//     size, the number of boxes or the speed in the options screen, quit, start
//     again — the window comes back the size you left it. Open the file in an
//     editor and it lists every setting the game has, because reading a setting
//     declares it. Break a line in it on purpose and only that line is lost.
//
//   - `world.d1save` is a **save**: this program writes it and this program
//     reads it. Press S while playing, quit, start again, press L, and every
//     box is back where it was, moving the way it was. It is the same text
//     format, with the opposite policy on damage — a save is refused whole
//     rather than half-loaded.
//
// Both are worth opening in a text editor while the program is running. That is
// most of the argument for the format.
//
// Controls:
//   ENTER  start / resume        ESC   pause, and back out of a menu
//   I      interpolation on/off  R     reset the boxes        Q  quit
//   S      save the world        L     load it back
//   O      options (from the menu)     arrows change a setting
//   F1     developer panel
//
// And from a terminal, without watching it:
//
//     printf 'scenes\nplay\nscenes\nsave\nreset\nload\nscenes\nquit\n' | ./20_game
//
// ...fed about a second apart, so each `scenes` reports the frame after the
// command above it rather than the frame before.

#include "d1/assets/library.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/random.h"
#include "d1/game/app.h"
#include "d1/game/config.h"
#include "d1/game/save_file.h"
#include "d1/game/scene_stack.h"
#include "d1/math/mat.h"
#include "d1/math/scalar.h"
#include "d1/math/vec.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"

#include <imgui.h>

#include <cstring>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace {

using d1::Vec2;
using d1::Vec4;
using d1::game::App;
using d1::game::Config;
using d1::game::SaveFile;
using d1::game::SaveWriter;
using d1::game::Scene;
using d1::game::SceneStack;
using d1::game::Section;

// ---------------------------------------------------------------- the world
//
// Deliberately tiny. What is being shown is the loop and the stack, not the
// simulation — but it steps at a fixed rate and keeps its previous position,
// because that is what makes `alpha` mean something.

// d1::clamp is float and double only, on purpose: architecture rule 2 keeps
// the maths types apart. A setting that counts things needs its own.
long long clamp_int(long long value, long long lo, long long hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

struct Box {
    Vec2  previous{ 0.0f, 0.0f };
    Vec2  position{ 0.0f, 0.0f };
    Vec2  velocity{ 0.0f, 0.0f };
    Vec4  colour{ 1.0f, 1.0f, 1.0f, 1.0f };
    float size = 28.0f;
};

struct World {
    std::vector<Box> boxes;
    float            width  = 1280.0f;
    float            height = 720.0f;
    int              steps  = 0;

    // Both come from the config file, which is what gives a setting somewhere
    // to land other than a variable nobody can see.
    int   count = 14;
    float speed = 1.0f;

    void reset(d1::Random& rng) {
        boxes.clear();
        steps = 0;
        for (int i = 0; i < count; ++i) {
            Box box;
            box.position = { rng.range(80.0f, width - 80.0f),
                             rng.range(80.0f, height - 80.0f) };
            box.previous = box.position;
            box.velocity = { rng.range(-260.0f, 260.0f) * speed,
                             rng.range(-260.0f, 260.0f) * speed };
            box.colour   = { rng.range(0.35f, 1.0f), rng.range(0.45f, 1.0f),
                             rng.range(0.55f, 1.0f), 1.0f };
            box.size     = rng.range(18.0f, 44.0f);
            boxes.push_back(box);
        }
    }

    // One fixed step. Nothing here reads the frame rate, which is the whole
    // point of it being fixed.
    void step(float dt) {
        ++steps;
        for (Box& box : boxes) {
            box.previous = box.position;
            box.position += box.velocity * dt;

            const float half = box.size * 0.5f;
            if (box.position.x < half || box.position.x > width - half) {
                box.velocity.x = -box.velocity.x;
                box.position.x = d1::clamp(box.position.x, half, width - half);
            }
            if (box.position.y < half || box.position.y > height - half) {
                box.velocity.y = -box.velocity.y;
                box.position.y = d1::clamp(box.position.y, half, height - half);
            }
        }
    }
};

// -------------------------------------------------------------- the program
//
// One object holding everything the scenes capture. It outlives the stack,
// which is the arrangement scene_stack.h asks for: the stack holds callbacks,
// and whatever they capture is somebody else's to own.

struct Game {
    App&                        app;
    Config&                     config;
    std::filesystem::path       data_dir;
    d1::assets::Library         assets;
    d1::render2d::SpriteBatch   batch;
    d1::render2d::ShapeRenderer shapes;
    d1::render2d::GlyphAtlas    glyphs;
    d1::assets::Asset<d1::render2d::Font> font;

    SceneStack scenes;
    World      world;
    d1::Random rng{ 20250919 };

    bool        interpolate = true;
    int         reloads     = 0;
    int         option      = 0;   // which options row is selected
    std::string last_message;   // what the last save or load did, shown on screen

    Game(App& a, Config& c, std::filesystem::path dir)
        : app(a), config(c), data_dir(std::move(dir)) {}

    bool create() {
        if (!batch.create(2048)) return false;
        if (!shapes.create()) return false;
        if (!glyphs.create(1024)) return false;

        font = assets.fonts.load("fonts/DroidSans.ttf");
        if (!font.valid()) return false;

        world.width  = static_cast<float>(app.window().width());
        world.height = static_cast<float>(app.window().height());
        world.reset(rng);
        return true;
    }

    const d1::render2d::Font* face() { return assets.fonts.get(font); }

    // ---- the two files -------------------------------------------------

    std::filesystem::path save_path() const { return data_dir / "world.d1save"; }

    bool has_save() const {
        std::error_code ec;
        return std::filesystem::exists(save_path(), ec);
    }

    // The whole world, as named values. Every box is its own `[box]` section,
    // which is the repeated-section case the format exists for — and because
    // each field is named, adding one to Box later does not stop this file
    // loading.
    bool save_world() {
        SaveWriter w;
        w.comment("d1 20_game save file");
        w.comment("written by this program and read by this program -- but it is");
        w.comment("text on purpose, so it can be opened, read and edited by hand.");
        w.blank();
        w.begin("world");
        w.set("version", 1);
        w.set("steps", world.steps);
        w.set("interpolate", interpolate);
        w.set("size", Vec2{ world.width, world.height });

        for (const Box& box : world.boxes) {
            w.blank();
            w.begin("box");
            w.set("at", box.position);
            w.set("velocity", box.velocity);
            w.set("colour", d1::Vec3{ box.colour.x, box.colour.y, box.colour.z });
            w.set("size", box.size);
        }

        const bool ok = w.write(save_path());
        last_message  = ok ? std::format("saved {} boxes to {}", world.boxes.size(),
                                         save_path().filename().string())
                           : "save failed -- see the log";
        return ok;
    }

    // Refused whole rather than half-loaded: a world missing whatever came
    // after a damaged line is worse than no load at all, and nothing would say
    // so. That is `from_file`, the strict door.
    bool load_world() {
        std::optional<SaveFile> file = SaveFile::from_file(save_path());
        if (!file) {
            // The refusal itself is logged by SaveFile; this is what the
            // player sees. A save is refused whole rather than half-loaded, so
            // the world in front of them is untouched.
            last_message = "no save to load, or it is damaged -- the world is unchanged";
            return false;
        }

        if (const Section* w = file->find("world")) {
            world.steps = static_cast<int>(w->get_int("steps", 0));
            interpolate = w->get_bool("interpolate", interpolate);
            // A key this build has never written. It is absent, it is silent,
            // and the default stands -- which is the whole point of naming
            // fields rather than counting to them.
            const float era = w->get_float("era_added_in_a_later_build", -1.0f);
            if (era >= 0.0f) d1::log_info("the save came from a newer build");
        }

        world.boxes.clear();
        world.boxes.reserve(file->count("box"));
        for (const Section& s : file->sections()) {
            if (s.name() != "box") continue;
            Box box;
            box.position = s.get_vec2("at", {});
            box.previous = box.position;
            box.velocity = s.get_vec2("velocity", {});
            const d1::Vec3 rgb = s.get_vec3("colour", { 1.0f, 1.0f, 1.0f });
            box.colour   = { rgb.x, rgb.y, rgb.z, 1.0f };
            box.size     = s.get_float("size", 28.0f);
            world.boxes.push_back(box);
        }

        last_message = std::format("loaded {} boxes at step {}", world.boxes.size(), world.steps);
        return true;
    }

    // Reads every setting the game has, which is also what writes them into
    // the file the first time. Called once at startup, and again whenever the
    // options screen has changed something.
    void apply_config() {
        world.count = static_cast<int>(config.get_int("game", "boxes", 14));
        world.speed = config.get_float("game", "speed", 1.0f);
        interpolate = config.get_bool("game", "interpolation", true);
    }

    // Both renderers draw in pixels with y downward, the convention
    // render2d committed to at step 11.
    d1::Mat4 view() const { return d1::ortho_2d(world.width, world.height); }

    // **Shapes first, then text**, and the order is not a preference. A layer
    // sorts within one renderer and says nothing about another, so what
    // decides whether text lands on top of a panel is which flush ran last.
    // Written the other way round first, and the example said so immediately:
    // the "paused" heading came out nearly invisible under its own panel and a
    // box was painted across the frame counter. `ui::Context` reached the same
    // answer at step 17 and its header records it in one line.
    void flush() {
        shapes.flush(view(), app.window().width(), app.window().height());
        batch.flush(view());
    }

    // **Centring needs a width, and that is not a quirk of this example.**
    // `draw_text` aligns within the text *block*, and with no wrap width the
    // block is the widest line -- so a single centred line has zero slack and
    // stays flush left at the anchor. Found at step 20b by measuring the
    // pixels in a screenshot rather than by looking at it: every "centred"
    // heading in this file, including the two written at step 20a, started at
    // exactly the panel's centre and ran off to the right. Nothing was wrong
    // with the engine and nothing failed; the example was calling it wrong.
    //
    // So a centred line passes the box it is being centred in, and anchors at
    // that box's left edge. See REFERENCE.md on `render2d/text.h`.
    void text(Vec2 at, std::string_view s, float size, Vec4 colour,
              d1::render2d::Align align = d1::render2d::Align::Left,
              float box_width = 0.0f) {
        const d1::render2d::Font* f = face();
        if (!f) return;
        d1::render2d::draw_text(batch, glyphs,
                                { .font = f, .pixel_height = size, .colour = colour,
                                  .layer = 8, .wrap_width = box_width, .align = align },
                                at, s);
    }

    // The common case: centre this line on `centre_x` inside a box `width`
    // wide. Saves every call site repeating the same subtraction.
    void text_centred(float centre_x, float y, std::string_view s, float size, Vec4 colour,
                      float width) {
        text({ centre_x - width * 0.5f, y }, s, size, colour, d1::render2d::Align::Centre,
             width);
    }

    // ---- the three scenes ----------------------------------------------

    Scene menu_scene();
    Scene play_scene();
    Scene pause_scene();
    Scene options_scene();
};

Scene Game::menu_scene() {
    return Scene{
        .name     = "menu",
        .on_enter = [] { d1::log_info("menu"); },
        .update   = [this](float) {
            if (app.debug_ui().wants_keyboard()) return;
            if (app.input().pressed(d1::Key::Enter)) scenes.push(play_scene());
            if (app.input().pressed(d1::Key::O)) scenes.push(options_scene());
            if (app.input().pressed(d1::Key::L) && has_save()) {
                load_world();
                scenes.push(play_scene());
            }
            if (app.input().pressed(d1::Key::Q)) app.request_quit();
        },
        .draw = [this](float) {
            const float cx = world.width * 0.5f;
            shapes.rect({ cx, world.height * 0.5f }, { 520.0f, 240.0f },
                        { .colour = { 0.10f, 0.12f, 0.17f, 0.96f }, .layer = 2 }, 14.0f);
            text_centred(cx, world.height * 0.5f - 74.0f, "d1", 56.0f,
                         { 0.93f, 0.95f, 1.0f, 1.0f }, 520.0f);
            text_centred(cx, world.height * 0.5f - 4.0f, "app loop, scenes, saves and config",
                         19.0f, { 0.66f, 0.72f, 0.84f, 1.0f }, 520.0f);
            text_centred(cx, world.height * 0.5f + 34.0f,
                         has_save() ? "ENTER play    L continue    O options    Q quit"
                                    : "ENTER  play      O  options      Q  quit",
                         17.0f, { 0.55f, 0.62f, 0.74f, 1.0f }, 520.0f);
            text_centred(cx, world.height * 0.5f + 66.0f,
                         std::format("settings and saves live in {}",
                                     data_dir.filename().string()),
                         13.0f, { 0.40f, 0.45f, 0.56f, 1.0f }, 520.0f);
            flush();
        },
    };
}

Scene Game::play_scene() {
    return Scene{
        .name      = "play",
        .on_enter  = [] { d1::log_info("play"); },
        .on_pause  = [] { d1::log_info("play paused - the world stops, the picture stays"); },
        .on_resume = [] { d1::log_info("play resumed"); },

        .update = [this](float) {
            reloads += assets.reload_changed();
            if (app.debug_ui().wants_keyboard()) return;
            if (app.input().pressed(d1::Key::Escape)) scenes.push(pause_scene());
            if (app.input().pressed(d1::Key::I)) interpolate = !interpolate;
            if (app.input().pressed(d1::Key::R)) world.reset(rng);
            if (app.input().pressed(d1::Key::S)) save_world();
            if (app.input().pressed(d1::Key::L)) load_world();
        },

        // The only place the simulation advances. Called zero, one or several
        // times a frame, never at the frame rate.
        .fixed_update = [this](float dt) { world.step(dt); },

        .draw = [this](float alpha) {
            const float t = interpolate ? alpha : 1.0f;
            for (const Box& box : world.boxes) {
                const Vec2 at = d1::lerp(box.previous, box.position, t);
                shapes.rect(at, { box.size, box.size }, { .colour = box.colour, .layer = 3 },
                            6.0f);
            }
            text({ 24.0f, 24.0f },
                 std::format("{} steps   {:.0f} fps   interpolation {}", world.steps,
                             app.timer().fps(), interpolate ? "on" : "off"),
                 16.0f, { 0.72f, 0.78f, 0.88f, 1.0f });
            text({ 24.0f, world.height - 40.0f },
                 "ESC pause    I interpolation    R reset    S save    L load    F1 panel",
                 15.0f, { 0.48f, 0.54f, 0.66f, 1.0f });
            if (!last_message.empty())
                text({ 24.0f, 48.0f }, last_message, 15.0f, { 0.60f, 0.85f, 0.65f, 1.0f });
            flush();
        },
    };
}

Scene Game::pause_scene() {
    return Scene{
        .name     = "pause",
        .on_enter = [] { d1::log_info("paused"); },
        .update   = [this](float) {
            if (app.debug_ui().wants_keyboard()) return;
            if (app.input().pressed(d1::Key::Escape) || app.input().pressed(d1::Key::Enter)) {
                scenes.pop();
            }
            // Popping twice from a menu leaves the stack empty, and App's
            // run() stops when it is. That is the way out of the program that
            // is not a quit command.
            if (app.input().pressed(d1::Key::Q)) {
                scenes.pop();
                scenes.pop();
            }
        },
        .draw = [this](float) {
            // Over the whole window, so the frozen world is dimmed rather than
            // hidden -- which is only possible because the world drew first.
            shapes.rect({ world.width * 0.5f, world.height * 0.5f },
                        { world.width, world.height },
                        { .colour = { 0.02f, 0.03f, 0.05f, 0.62f }, .layer = 5 });
            const float cx = world.width * 0.5f;
            shapes.rect({ cx, world.height * 0.5f }, { 420.0f, 170.0f },
                        { .colour = { 0.12f, 0.14f, 0.20f, 0.97f }, .layer = 6 }, 12.0f);
            text_centred(cx, world.height * 0.5f - 48.0f, "paused", 38.0f,
                         { 0.95f, 0.96f, 1.0f, 1.0f }, 420.0f);
            text_centred(cx, world.height * 0.5f + 8.0f,
                         "the world behind is still drawn,\nand is not being updated", 16.0f,
                         { 0.62f, 0.68f, 0.80f, 1.0f }, 420.0f);
            text_centred(cx, world.height * 0.5f + 60.0f, "ESC resume      Q  main menu",
                         15.0f, { 0.52f, 0.58f, 0.70f, 1.0f }, 420.0f);
            flush();
        },

        // The two words that make this a stack. The world keeps being drawn
        // and stops being updated, and neither scene mentions the other.
        .draw_below   = true,
        .update_below = false,
    };
}

// The screen that changes a setting. **It hands nothing back**, which is the
// third question step 20b opened: `SceneStack` has no way for a scene to
// return a result when it exits, and this is the first thing that could have
// wanted one. It does not — the options screen holds a `Config&` it was handed
// and writes through it, exactly the way the pause menu already reaches the
// world. So `Scene` is unchanged, and the result channel stays unbuilt until
// something actually needs it.
Scene Game::options_scene() {
    return Scene{
        .name     = "options",
        .on_enter = [] { d1::log_info("options"); },
        .update   = [this](float) {
            if (app.debug_ui().wants_keyboard()) return;

            const bool left  = app.input().pressed(d1::Key::Left);
            const bool right = app.input().pressed(d1::Key::Right);
            if (left || right) {
                const int delta = right ? 1 : -1;
                switch (option) {
                    case 0: {
                        const long long w = config.get_int("window", "width", 1280);
                        config.set_int("window", "width", clamp_int(w + delta * 160, 640, 2560));
                        const long long h = config.get_int("window", "height", 720);
                        config.set_int("window", "height", clamp_int(h + delta * 90, 360, 1440));
                        break;
                    }
                    case 1: {
                        const long long n = config.get_int("game", "boxes", 14);
                        config.set_int("game", "boxes", clamp_int(n + delta * 2, 2, 60));
                        break;
                    }
                    case 2: {
                        const float sp = config.get_float("game", "speed", 1.0f);
                        config.set_float("game", "speed", d1::clamp(sp + float(delta) * 0.25f, 0.25f, 3.0f));
                        break;
                    }
                    default: {
                        config.set_bool("game", "interpolation",
                                        !config.get_bool("game", "interpolation", true));
                        break;
                    }
                }
                apply_config();
                world.reset(rng);
            }

            if (app.input().pressed(d1::Key::Down)) option = (option + 1) % 4;
            if (app.input().pressed(d1::Key::Up)) option = (option + 3) % 4;

            if (app.input().pressed(d1::Key::Escape) || app.input().pressed(d1::Key::Enter)) {
                // Written here rather than at shutdown, so that killing the
                // program instead of quitting it still keeps the settings.
                if (config.dirty()) config.save();
                scenes.pop();
            }
        },
        .draw = [this](float) {
            const float cx = world.width * 0.5f;
            const float cy = world.height * 0.5f;
            // Opaque, unlike the pause overlay. A pause panel wants the frozen
            // world faintly behind it; a settings panel wants its words legible,
            // and at 0.97 a box drifting past shows through them.
            shapes.rect({ cx, cy }, { 620.0f, 330.0f },
                        { .colour = { 0.10f, 0.12f, 0.17f, 1.0f }, .layer = 6 }, 14.0f);
            text_centred(cx, cy - 130.0f, "options", 34.0f, { 0.94f, 0.96f, 1.0f, 1.0f },
                         620.0f);

            const std::string lines[4] = {
                std::format("window        {} x {}   (applies at the next start)",
                            config.get_int("window", "width", 1280),
                            config.get_int("window", "height", 720)),
                std::format("boxes         {}", config.get_int("game", "boxes", 14)),
                std::format("speed         {:.2f}", config.get_float("game", "speed", 1.0f)),
                std::format("interpolation {}",
                            config.get_bool("game", "interpolation", true) ? "on" : "off"),
            };
            for (int i = 0; i < 4; ++i) {
                const bool  here = (i == option);
                const float y    = cy - 66.0f + float(i) * 34.0f;
                if (here)
                    shapes.rect({ cx, y + 6.0f }, { 560.0f, 28.0f },
                                { .colour = { 0.20f, 0.26f, 0.38f, 0.95f }, .layer = 7 }, 6.0f);
                text({ cx - 260.0f, y }, lines[i], 17.0f,
                     here ? Vec4{ 1.0f, 1.0f, 1.0f, 1.0f } : Vec4{ 0.66f, 0.72f, 0.84f, 1.0f });
            }

            text_centred(cx, cy + 96.0f, "UP/DOWN choose      LEFT/RIGHT change      ESC back",
                         15.0f, { 0.52f, 0.58f, 0.70f, 1.0f }, 620.0f);
            text_centred(cx, cy + 126.0f,
                         "every one of these is a line in settings.cfg -- open it while this runs",
                         13.0f, { 0.42f, 0.48f, 0.58f, 1.0f }, 620.0f);
            flush();
        },
        .draw_below = true,
    };
}

// ------------------------------------------------------------- the console
//
// So the whole thing can be driven from a terminal with nothing to look at.

void cmd_scenes(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.app.console().print(std::format("{} scenes, {} updating, {} drawing",
                                         game.scenes.size(), game.scenes.updating_count(),
                                         game.scenes.drawing_count()));
    for (std::size_t i = 0; i < game.scenes.size(); ++i) {
        const Scene* s = game.scenes.at(i);
        game.app.console().print(std::format("  {}. {}{}", i, s->name,
                                             s->draw_below ? "  (draws the one below)" : ""));
    }
    game.app.console().print(std::format("  {} fixed steps so far", game.world.steps));
}

void cmd_play(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.scenes.push(game.play_scene());
    game.app.console().print("pushed the play scene");
}

void cmd_pause(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.scenes.push(game.pause_scene());
    game.app.console().print("pushed the pause scene");
}

void cmd_back(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.scenes.pop();
    game.app.console().print("popped the top scene");
}

void cmd_options(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.scenes.push(game.options_scene());
    game.app.console().print("pushed the options scene");
}

void cmd_save(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.save_world();
    game.app.console().print(game.last_message);
}

void cmd_load(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.load_world();
    game.app.console().print(game.last_message);
}

void cmd_reset(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.world.reset(game.rng);
    game.app.console().print(std::format("reset to {} fresh boxes", game.world.boxes.size()));
}

// Prints the config the way the file holds it, so a terminal run can show that
// reading a setting is what put it in the file.
void cmd_settings(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.app.console().print(std::format("{} ({} unusable line(s))",
                                         game.config.path().string(), game.config.bad_lines()));
    for (const Section& s : game.config.document().sections()) {
        game.app.console().print(std::format("  [{}]", s.name()));
        for (const d1::game::KeyValue& kv : s.pairs())
            game.app.console().print(std::format("    {} = {}", kv.key, kv.value));
    }
    game.app.console().print(game.config.dirty() ? "  (unsaved changes)" : "  (saved)");
}

// What a box actually is right now, so a save and a load can be compared in a
// terminal rather than by eye.
void cmd_world(void* user, int, const char* const*) {
    Game& game = *static_cast<Game*>(user);
    game.app.console().print(std::format("{} boxes, step {}, interpolation {}",
                                         game.world.boxes.size(), game.world.steps,
                                         game.interpolate ? "on" : "off"));
    const std::size_t shown = game.world.boxes.size() < 3 ? game.world.boxes.size() : 3;
    for (std::size_t i = 0; i < shown; ++i) {
        const Box& b = game.world.boxes[i];
        game.app.console().print(std::format("  box {}: at {:.3f} {:.3f}  vel {:.3f} {:.3f}",
                                             i, b.position.x, b.position.y,
                                             b.velocity.x, b.velocity.y));
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// This is the part worth comparing against any other example's main().

int main() {
    // Beside wherever this was launched from, in a folder of its own so it is
    // obvious what to delete. A shipped game would use a per-user directory;
    // an example should leave one tidy pile and not scatter files.
    std::error_code ec;
    const std::filesystem::path data_dir = std::filesystem::current_path(ec) / "20_game_data";
    std::filesystem::create_directories(data_dir, ec);

    // **The config is read before the window exists**, because the window size
    // is one of the things it holds. This ordering is the reason a config is
    // not just a save with a different name: it has to be available before the
    // things it configures are built.
    Config config = Config::load(data_dir / "settings.cfg");
    config.set_header("d1 20_game settings -- this file is meant to be opened and edited");

    const int width  = static_cast<int>(config.get_int("window", "width", 1280));
    const int height = static_cast<int>(config.get_int("window", "height", 720));

    App app({ .window = { .title = "d1 - 20 game", .width = width, .height = height,
                          .vsync = true, .close_on_escape = false } });
    if (!app.ok()) return 1;

    Game game(app, config, data_dir);
    if (!game.create()) return 1;

    // Reading the rest of the settings is also what writes them into the file
    // on a first run, so settings.cfg lists everything after one launch rather
    // than only what somebody changed.
    game.apply_config();
    game.world.reset(game.rng);
    if (config.dirty()) config.save();

    app.console().add_command("scenes", "scenes - what is on the stack", &cmd_scenes, &game);
    app.console().add_command("play", "play - push the play scene", &cmd_play, &game);
    app.console().add_command("pause", "pause - push the pause scene", &cmd_pause, &game);
    app.console().add_command("back", "back - pop the top scene", &cmd_back, &game);
    app.console().add_command("options", "options - push the options scene", &cmd_options, &game);
    app.console().add_command("save", "save - write the world to disk", &cmd_save, &game);
    app.console().add_command("load", "load - read the world back", &cmd_load, &game);
    app.console().add_command("reset", "reset - fresh boxes", &cmd_reset, &game);
    app.console().add_command("settings", "settings - what the config file holds", &cmd_settings,
                              &game);
    app.console().add_command("world", "world - what the boxes are doing", &cmd_world, &game);
    app.console().print(std::format("settings and saves are in {}", data_dir.string()));
    app.console().print("ENTER to play, S saves, L loads. 'settings' shows the config.");

    game.scenes.push(game.menu_scene());
    const int rc = app.run(game.scenes);

    // On the way out. A config is written when it changed; the world is not
    // saved behind the player's back, because a save is theirs to ask for.
    if (config.dirty()) config.save();
    return rc;
}
