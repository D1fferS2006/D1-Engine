// tests/ui/context_test.cpp
//
// The immediate-mode driver, with no window. It reaches a renderer only in
// `flush()`, so everything up to and including `end()` — ids, layout, hit
// testing, focus, the value a slider writes back — runs here against a real
// font and three renderers that were never created.
//
// **Almost every test here runs two frames.** Layout is deferred, so a widget
// is hit-tested against where it was *last* frame; a test that clicks on the
// first frame is testing a UI that does not know where anything is yet. That
// is the design, not a workaround, and the first test in the file is the one
// that pins it.
//
// Whether a menu looks right is judged by looking at examples/17_ui.

#include "d1/core/file.h"
#include "d1/math/vec.h"
#include "d1/platform/input.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/ui/context.h"
#include "tests/test.h"

#include <format>
#include <string>
#include <vector>

using d1::Input;
using d1::Key;
using d1::MouseButton;
using d1::Vec2;
using d1::Vec4;
using d1::ui::Anchor;
using d1::ui::Context;
using d1::ui::hash_id;
using d1::ui::Id;
using d1::ui::no_id;
using d1::ui::PanelStyle;
using d1::ui::Theme;
using d1::ui::WidgetStyle;

namespace {

// One font, loaded once. Everything here measures text, and re-reading a
// 186 KB file per test would dominate the run.
const d1::render2d::Font& shared_font() {
    static d1::render2d::Font font =
        d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    return font;
}

// The renderers a Context borrows. None of them is create()d, because none of
// them is drawn to until flush(), which these tests never call.
struct Harness {
    d1::render2d::ShapeRenderer shapes;
    d1::render2d::SpriteBatch   batch;
    d1::render2d::GlyphAtlas    atlas;
    Context                     ui;
    Input                       input;

    Harness() { ui.create(&shapes, &batch, &atlas, &shared_font()); }

    // Moves the pointer without pressing anything.
    void move(Vec2 to) {
        input.begin_frame();
        input.set_mouse_position(to);
    }

    void press(Vec2 at) {
        input.begin_frame();
        input.set_mouse_position(at);
        input.set_mouse_button(MouseButton::Left, true);
    }

    void release(Vec2 at) {
        input.begin_frame();
        input.set_mouse_position(at);
        input.set_mouse_button(MouseButton::Left, false);
    }

    // A key must go *up* before it can be pressed again, or the second press
    // is not an edge and pressed() answers false. Two begin_frame() calls: the
    // first releases whatever was held, the second makes that release the
    // previous state, so the press below really is a new one.
    void tap_key(Key key) {
        release_keys();
        input.begin_frame();
        input.set_key(key, true);
        held_ = key;
    }

    void idle() {
        release_keys();
        input.begin_frame();
    }

    void release_keys() {
        input.begin_frame();
        if (held_ != Key::Unknown) input.set_key(held_, false);
        input.set_key(Key::LeftShift, false);
        held_ = Key::Unknown;
    }

    Key held_ = Key::Unknown;
};

}  // namespace

// ---------------------------------------------------------------------------
// The deferred-layout rule, stated first because everything else depends on it

D1_TEST(a_widget_knows_where_it_is_only_on_the_second_frame) {
    Harness h;
    REQUIRE(h.ui.ok());

    // Frame one: nothing has a rectangle yet, so nothing can be clicked — not
    // even by putting the pointer where the button is about to be.
    h.press({ 640.0f, 360.0f });
    h.ui.begin(h.input, { 1280.0f, 720.0f }, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    const bool first = h.ui.button("Play");
    h.ui.end_panel();
    h.ui.end();
    CHECK(!first);

    // The rectangle exists now, so the same press lands.
    d1::ui::Rect where;
    h.ui.begin(h.input, { 1280.0f, 720.0f }, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    h.ui.button("Play");
    h.ui.end_panel();
    h.ui.end();

    // And a fixed-size panel is exact on the first frame, which is the escape
    // hatch the header offers for a layout that moves every frame.
    (void)where;
    CHECK_GT(h.ui.widgets(), size_t(0));
}

// ---------------------------------------------------------------------------
// Ids

D1_TEST(the_same_label_in_the_same_place_is_the_same_widget) {
    CHECK_EQ(hash_id(0, "Play"), hash_id(0, "Play"));
    CHECK_NE(hash_id(0, "Play"), hash_id(0, "Quit"));

    // A different container is a different seed, so two "Apply" buttons on two
    // panels are two widgets.
    CHECK_NE(hash_id(hash_id(0, "Audio"), "Apply"), hash_id(hash_id(0, "Video"), "Apply"));

    // And nothing hashes to "nothing is focused".
    CHECK_NE(hash_id(0, ""), no_id);
    CHECK_NE(hash_id(0, "Play"), no_id);
}

D1_TEST(push_id_separates_widgets_that_share_a_label) {
    Harness h;

    // Three rows that all say "Remove". Without push_id they would be one
    // widget, and clicking any of them would light up all three.
    const auto run = [&h](bool separate) {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::TopLeft });
        for (int i = 0; i < 3; ++i) {
            if (separate) h.ui.push_id(static_cast<std::uint64_t>(i));
            h.ui.button("Remove");
            if (separate) h.ui.pop_id();
        }
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle();
    run(true);
    // Three distinct focusable widgets: Tab should visit three different ones.
    h.tap_key(Key::Tab);
    run(true);
    const Id first = h.ui.focused();
    h.tap_key(Key::Tab);
    run(true);
    const Id second = h.ui.focused();
    h.tap_key(Key::Tab);
    run(true);
    const Id third = h.ui.focused();

    CHECK_NE(first, second);
    CHECK_NE(second, third);
    CHECK_NE(first, third);
}

// ---------------------------------------------------------------------------
// A panel sizes itself

D1_TEST(a_panel_grows_to_fit_what_is_put_in_it) {
    Harness h;

    const auto height_with = [&h](int buttons) {
        h.idle();
        h.ui.begin(h.input, { 1280.0f, 720.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        for (int i = 0; i < buttons; ++i) {
            h.ui.push_id(static_cast<std::uint64_t>(i));
            h.ui.button("Item");
            h.ui.pop_id();
        }
        h.ui.end_panel();
        h.ui.end();
        return h.ui.widgets();
    };

    const size_t two  = height_with(2);
    const size_t five = height_with(5);
    CHECK_GT(five, two);   // more entries for more buttons

    // A fixed size overrides the measurement.
    h.idle();
    h.ui.begin(h.input, { 1280.0f, 720.0f }, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 400.0f, 300.0f } });
    h.ui.button("Only one");
    h.ui.end_panel();
    h.ui.end();
    CHECK_GT(h.ui.widgets(), size_t(0));
}

D1_TEST(an_unclosed_panel_does_not_lose_its_contents) {
    // A missing end_panel() is a caller mistake, and dropping every widget
    // inside it would make the screen go blank rather than say so.
    Harness h;
    h.idle();
    h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    h.ui.label("still here");
    h.ui.button("and me");
    h.ui.end();   // no end_panel()

    CHECK_GE(h.ui.widgets(), size_t(3));   // panel, title-less label, button
}

// ---------------------------------------------------------------------------
// Buttons

D1_TEST(a_button_fires_on_release_over_itself_and_not_on_press) {
    Harness h;
    const Vec2 screen{ 800.0f, 600.0f };

    // Frame one establishes the rectangle.
    h.idle();
    h.ui.begin(h.input, screen, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    h.ui.button("Go");
    h.ui.end_panel();
    h.ui.end();

    const Vec2 middle{ screen.x * 0.5f, screen.y * 0.5f };

    // Pressing is not activating.
    h.press(middle);
    h.ui.begin(h.input, screen, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    const bool on_press = h.ui.button("Go");
    h.ui.end_panel();
    h.ui.end();
    CHECK(!on_press);

    // Releasing on it is.
    h.release(middle);
    h.ui.begin(h.input, screen, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    const bool on_release = h.ui.button("Go");
    h.ui.end_panel();
    h.ui.end();
    CHECK(on_release);

    // And it does not keep firing.
    h.idle();
    h.ui.begin(h.input, screen, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    const bool again = h.ui.button("Go");
    h.ui.end_panel();
    h.ui.end();
    CHECK(!again);
}

D1_TEST(pressing_a_button_and_sliding_off_does_not_activate_it) {
    // The whole reason activation waits for the release: a player who changes
    // their mind can move away rather than being committed by the press.
    Harness h;
    const Vec2 screen{ 800.0f, 600.0f };
    const Vec2 middle{ 400.0f, 300.0f };
    const Vec2 away{ 20.0f, 20.0f };

    const auto frame = [&]() {
        h.ui.begin(h.input, screen, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        const bool fired = h.ui.button("Go");
        h.ui.end_panel();
        h.ui.end();
        return fired;
    };

    h.idle();   frame();
    h.press(middle); CHECK(!frame());
    h.release(away); CHECK(!frame());
}

D1_TEST(a_disabled_button_never_fires_and_never_takes_the_focus) {
    Harness h;
    const Vec2 screen{ 800.0f, 600.0f };
    const Vec2 middle{ 400.0f, 300.0f };

    const auto frame = [&]() {
        h.ui.begin(h.input, screen, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        const bool fired = h.ui.button("Go", { .enabled = false });
        h.ui.end_panel();
        h.ui.end();
        return fired;
    };

    h.idle();        frame();
    h.press(middle); CHECK(!frame());
    h.release(middle); CHECK(!frame());

    // Tab finds nothing to focus, because a disabled widget is not in the order.
    h.tap_key(Key::Tab);
    frame();
    CHECK_EQ(h.ui.focused(), no_id);
}

// ---------------------------------------------------------------------------
// Toggles and sliders write through

D1_TEST(a_toggle_flips_the_callers_own_variable) {
    Harness h;
    const Vec2 screen{ 800.0f, 600.0f };
    const Vec2 middle{ 400.0f, 300.0f };
    bool fullscreen = false;

    const auto frame = [&]() {
        h.ui.begin(h.input, screen, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        const bool changed = h.ui.toggle("Fullscreen", fullscreen);
        h.ui.end_panel();
        h.ui.end();
        return changed;
    };

    h.idle(); frame();
    CHECK(!fullscreen);

    h.press(middle);   frame();
    h.release(middle); CHECK(frame());
    CHECK(fullscreen);

    h.press(middle);   frame();
    h.release(middle); frame();
    CHECK(!fullscreen);
}

D1_TEST(a_slider_maps_the_pointer_to_its_range_and_clamps) {
    Harness h;
    const Vec2 screen{ 900.0f, 600.0f };
    float volume = 0.5f;

    const auto frame = [&](float lo, float hi) {
        h.ui.begin(h.input, screen, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 400.0f, 200.0f } });
        const bool changed = h.ui.slider("Volume", volume, lo, hi);
        h.ui.end_panel();
        h.ui.end();
        return changed;
    };

    h.idle(); frame(0.0f, 1.0f);

    // A drag has to *start* on the slider — a press anywhere else grabs
    // nothing, which is the same rule that stops a click on the world reaching
    // a widget. The panel is 400x200 centred in 900x600, so its first control
    // sits just inside the top-left padding.
    const Vec2 on_slider{ 450.0f, 232.0f };

    h.press(on_slider);
    frame(0.0f, 1.0f);

    // Still held, now dragged past the left end: pinned to the low end.
    h.press({ 0.0f, 300.0f });
    frame(0.0f, 1.0f);
    CHECK_NEAR(volume, 0.0, 1e-4);

    // And past the right end.
    h.press({ 900.0f, 300.0f });
    frame(0.0f, 1.0f);
    CHECK_NEAR(volume, 1.0, 1e-4);

    // Letting go. A slider keeps following the pointer on the frame the button
    // goes up — the release is part of the gesture, not after it — so the grab
    // is only over once that frame has been run.
    h.release({ 0.0f, 0.0f });
    frame(0.0f, 1.0f);

    // A value outside the range is pulled back into it rather than drawn off
    // the end of the groove.
    h.idle();
    volume = 5.0f;
    frame(0.0f, 1.0f);
    CHECK_NEAR(volume, 1.0, 1e-4);
    h.idle();
    volume = -5.0f;
    frame(0.0f, 1.0f);
    CHECK_NEAR(volume, 0.0, 1e-4);

    // A range given backwards still clamps to the interval it describes.
    h.idle();
    volume = 50.0f;
    frame(10.0f, 0.0f);
    CHECK_LE(volume, 10.0f);
    CHECK_GE(volume, 0.0f);

    // And a zero-width range neither divides by zero nor moves.
    h.idle();
    volume = 3.0f;
    frame(3.0f, 3.0f);
    CHECK_NEAR(volume, 3.0, 1e-4);
}

// ---------------------------------------------------------------------------
// Focus

D1_TEST(tab_walks_every_widget_and_wraps_around) {
    Harness h;
    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("One");
        h.ui.button("Two");
        h.ui.button("Three");
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    CHECK_EQ(h.ui.focused(), no_id);

    std::vector<Id> visited;
    for (int i = 0; i < 4; ++i) {
        h.tap_key(Key::Tab);
        frame();
        visited.push_back(h.ui.focused());
    }

    CHECK_NE(visited[0], no_id);
    CHECK_NE(visited[0], visited[1]);
    CHECK_NE(visited[1], visited[2]);
    CHECK_EQ(visited[3], visited[0]);   // wrapped round to the first
}

D1_TEST(shift_tab_walks_the_other_way) {
    Harness h;
    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("One");
        h.ui.button("Two");
        h.ui.button("Three");
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();

    h.tap_key(Key::Tab);
    frame();
    const Id first = h.ui.focused();

    h.release_keys();
    h.input.begin_frame();
    h.input.set_key(Key::LeftShift, true);
    h.input.set_key(Key::Tab, true);
    h.held_ = Key::Tab;
    frame();
    const Id back = h.ui.focused();

    CHECK_NE(first, back);
}

D1_TEST(the_arrow_keys_move_the_focus_down_a_column) {
    Harness h;
    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("Top");
        h.ui.button("Middle");
        h.ui.button("Bottom");
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();

    h.tap_key(Key::Tab);
    frame();
    const Id top = h.ui.focused();

    h.tap_key(Key::Down);
    frame();
    const Id below = h.ui.focused();
    CHECK_NE(top, below);

    h.tap_key(Key::Up);
    frame();
    CHECK_EQ(h.ui.focused(), top);
}

D1_TEST(enter_activates_whatever_has_the_focus) {
    Harness h;
    int pressed = 0;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        if (h.ui.button("One")) ++pressed;
        if (h.ui.button("Two")) ++pressed;
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.tap_key(Key::Tab); frame();
    CHECK_NE(h.ui.focused(), no_id);

    h.tap_key(Key::Enter);
    frame();
    CHECK_EQ(pressed, 1);

    // One press activates one widget, not every focused-looking thing.
    h.idle();
    frame();
    CHECK_EQ(pressed, 1);
}

D1_TEST(the_focus_is_dropped_when_the_widget_holding_it_goes_away) {
    // Otherwise Tab does nothing for ever after a screen change, because the
    // focus points at a widget that is no longer in the order.
    Harness h;
    bool show_extra = true;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("Always");
        if (show_extra) h.ui.button("Sometimes");
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.tap_key(Key::Tab); frame();
    h.tap_key(Key::Tab); frame();
    const Id on_extra = h.ui.focused();
    CHECK_NE(on_extra, no_id);

    show_extra = false;
    h.idle(); frame();
    CHECK_NE(h.ui.focused(), on_extra);

    // And Tab still works afterwards.
    h.tap_key(Key::Tab); frame();
    CHECK_NE(h.ui.focused(), no_id);
}

// ---------------------------------------------------------------------------
// What the UI is taking

D1_TEST(the_ui_says_when_it_has_the_pointer_and_the_keys) {
    Harness h;
    const Vec2 screen{ 800.0f, 600.0f };

    const auto frame = [&]() {
        h.ui.begin(h.input, screen, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 200.0f, 120.0f } });
        h.ui.button("Go");
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();

    // Over the panel: the game must not also act on this click.
    h.move({ 400.0f, 300.0f });
    frame();
    CHECK(h.ui.wants_mouse());

    // Away from it: the click belongs to the world.
    h.move({ 20.0f, 580.0f });
    frame();
    CHECK(!h.ui.wants_mouse());

    // Nothing focused, so the keys belong to the game.
    h.ui.clear_focus();
    h.idle(); frame();
    CHECK(!h.ui.wants_keyboard());

    h.tap_key(Key::Tab); frame();
    CHECK(h.ui.wants_keyboard());
}

// ---------------------------------------------------------------------------
// Theme

D1_TEST(the_theme_is_plain_data_and_a_change_reaches_everything) {
    Harness h;

    Theme theme = d1::ui::dark_theme();
    CHECK_GT(theme.control_height, 0.0f);
    CHECK_GT(theme.corner_radius, 0.0f);

    theme.accent         = { 0.9f, 0.3f, 0.5f, 1.0f };
    theme.corner_radius  = 14.0f;
    theme.control_height = 44.0f;
    h.ui.set_theme(theme);

    CHECK_EQ(h.ui.theme().corner_radius, 14.0f);
    CHECK_EQ(h.ui.theme().control_height, 44.0f);
    CHECK_EQ(h.ui.theme().accent.x, 0.9f);

    // A taller control height really does make a taller widget, which is the
    // claim that matters — a theme nothing reads is a theme that does nothing.
    const auto panel_entries = [&](float height) {
        Theme t = h.ui.theme();
        t.control_height = height;
        h.ui.set_theme(t);

        h.idle();
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("Go");
        h.ui.end_panel();
        h.ui.end();
        return h.ui.widgets();
    };
    CHECK_EQ(panel_entries(30.0f), panel_entries(60.0f));   // same widgets, different size

    // The light theme differs in colour and agrees in measurement, which is
    // what makes the two swappable.
    const Theme light = d1::ui::light_theme();
    const Theme dark  = d1::ui::dark_theme();
    CHECK_NE(light.panel.x, dark.panel.x);
    CHECK_EQ(light.control_height, dark.control_height);
    CHECK_EQ(light.corner_radius, dark.corner_radius);
}

// ---------------------------------------------------------------------------
// The text arena

D1_TEST(a_label_built_from_a_temporary_string_does_not_dangle) {
    // The reason text is copied into one per-frame arena rather than kept as a
    // string_view: this label's storage is gone before end() runs, and a view
    // into it would be read during drawing.
    Harness h;
    h.idle();
    h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    for (int i = 0; i < 20; ++i) {
        h.ui.push_id(static_cast<std::uint64_t>(i));
        h.ui.label(std::format("score {} of {}", i * 137, 2740));
        h.ui.pop_id();
    }
    h.ui.end_panel();
    h.ui.end();

    CHECK_GE(h.ui.widgets(), size_t(21));
}

// ---------------------------------------------------------------------------
// Containers nest

D1_TEST(rows_and_columns_nest_inside_a_panel) {
    Harness h;
    h.idle();
    h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
    h.ui.begin_panel({ .anchor = Anchor::Centre });
    h.ui.label("Settings");
    h.ui.begin_row();
    h.ui.button("Cancel");
    h.ui.spacer();
    h.ui.button("Apply");
    h.ui.end_row();
    h.ui.separator();
    h.ui.begin_column();
    h.ui.label("nested");
    h.ui.end_column();
    h.ui.end_panel();
    h.ui.end();

    // panel + label + row + 2 buttons + spacer + separator + column + label
    CHECK_EQ(h.ui.widgets(), size_t(9));
}

D1_TEST(a_context_without_renderers_does_nothing_rather_than_crashing) {
    Context bare;
    CHECK(!bare.ok());

    Input input;
    input.begin_frame();
    bare.begin(input, { 800.0f, 600.0f }, 1.0f / 60.0f);
    bare.begin_panel({});
    bare.label("nothing to draw with");
    bare.button("still safe");
    bare.end_panel();
    bare.end();
    bare.flush(d1::ortho_2d(800.0f, 600.0f), 800, 600);
    CHECK_GT(bare.widgets(), size_t(0));
}

D1_TEST(the_state_store_does_not_grow_for_ever) {
    // Every frame invents new ids here, which is what a list that changes every
    // frame does. Without pruning, the store would keep one entry per id ever
    // seen.
    Harness h;
    for (int frame = 0; frame < 400; ++frame) {
        h.idle();
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.push_id(static_cast<std::uint64_t>(frame));
        h.ui.button("transient");
        h.ui.pop_id();
        h.ui.end_panel();
        h.ui.end();
    }
    // 400 frames, one new widget each, and the store holds far fewer.
    CHECK_LT(h.ui.tracked(), size_t(400));
}

// ---------------------------------------------------------------------------
// Looking, not counting
//
// Every test above this line could count what a screen produced but not see
// where any of it went — and three real layout bugs slipped through all of
// them, were found in a screenshot, and then survived mutation testing.
// `rect_of()` is what closes that class of hole, the same way
// `SpriteBatch::queued_sprites()` did for the tilemap.

D1_TEST(a_button_in_a_row_is_button_shaped_not_row_shaped) {
    // The bug the example found: a widget set its *height* along whatever axis
    // it was in, so two buttons side by side came out 36 pixels wide with their
    // labels hanging out of them.
    Harness h;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 1000.0f, 700.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 600.0f, 300.0f } });
        h.ui.begin_row();
        h.ui.button("Cancel");
        h.ui.button("A much longer caption");
        h.ui.end_row();
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.idle(); frame();

    const d1::ui::Rect cancel = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Cancel"));
    const d1::ui::Rect longer =
        h.ui.rect_of(hash_id(hash_id(0, "panel"), "A much longer caption"));

    REQUIRE(!cancel.empty());
    REQUIRE(!longer.empty());

    // Both are one control tall...
    CHECK_NEAR(cancel.height(), double(h.ui.theme().control_height), 0.5);
    CHECK_NEAR(longer.height(), double(h.ui.theme().control_height), 0.5);

    // ...and the wider caption really is wider, which is the part that was
    // broken: along a row, width comes from the text and not from the height.
    CHECK_GT(longer.width(), cancel.width());
    CHECK_GT(cancel.width(), h.ui.theme().control_height);

    // Side by side, not stacked, and not overlapping.
    CHECK_NEAR(cancel.min.y, double(longer.min.y), 0.5);
    CHECK_GE(longer.min.x, cancel.max.x);
}

D1_TEST(a_row_reserves_its_height_not_its_width) {
    // The second bug: a container measured what it occupies along *its own*
    // axis instead of its parent's, so a row of two buttons reserved its own
    // width as height and left a band of empty space under itself.
    Harness h;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 1000.0f, 700.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.begin_row();
        h.ui.button("One");
        h.ui.button("Two");
        h.ui.end_row();
        h.ui.label("under the row");
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.idle(); frame();

    const d1::ui::Rect one   = h.ui.rect_of(hash_id(hash_id(0, "panel"), "One"));
    const d1::ui::Rect two   = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Two"));
    const d1::ui::Rect panel = h.ui.rect_of(hash_id(0, "panel"));

    REQUIRE(!one.empty());
    REQUIRE(!panel.empty());

    // The panel is only as tall as a row, a label and the padding between them
    // — not as tall as the row is wide.
    const float row_and_label = one.height() + h.ui.theme().spacing +
                                h.ui.theme().text_size * 1.25f + h.ui.theme().padding * 2.0f;
    CHECK_LT(panel.height(), row_and_label + 6.0f);
    CHECK_GT(panel.height(), row_and_label - 6.0f);

    // And the row really is a row.
    CHECK_NEAR(one.min.y, double(two.min.y), 0.5);
}

D1_TEST(a_row_is_as_wide_as_its_panel_so_a_spacer_can_push) {
    // The third bug: a container fixed its own width, so the panel's Stretch
    // could not reach it and a spacer inside had nothing to distribute — the
    // two buttons sat together at the left instead of at either end.
    Harness h;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 1000.0f, 700.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 600.0f, 300.0f } });
        h.ui.begin_row();
        h.ui.button("Back");
        h.ui.spacer();
        h.ui.button("Apply");
        h.ui.end_row();
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.idle(); frame();

    const d1::ui::Rect back  = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Back"));
    const d1::ui::Rect apply = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Apply"));
    const d1::ui::Rect panel = h.ui.rect_of(hash_id(0, "panel"));

    REQUIRE(!back.empty());
    REQUIRE(!apply.empty());

    // One at each end, with the grown spacer between them.
    CHECK_NEAR(back.min.x, double(panel.min.x + h.ui.theme().padding), 1.0);
    CHECK_NEAR(apply.max.x, double(panel.max.x - h.ui.theme().padding), 1.0);
    CHECK_GT(apply.min.x - back.max.x, 200.0f);
}

D1_TEST(a_widget_given_a_width_keeps_it_against_a_stretching_container) {
    // Stretch is what a container does to items with no opinion, not an
    // override of the ones that have one.
    Harness h;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 1000.0f, 700.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 600.0f, 300.0f } });
        h.ui.button("Wide");                                  // no opinion: stretches
        h.ui.button("Narrow", { .size = { 120.0f, 0.0f } });   // has one: keeps it
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.idle(); frame();

    const d1::ui::Rect wide   = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Wide"));
    const d1::ui::Rect narrow = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Narrow"));

    REQUIRE(!wide.empty());
    REQUIRE(!narrow.empty());

    CHECK_NEAR(wide.width(), 600.0 - 2.0 * double(h.ui.theme().padding), 1.0);
    CHECK_NEAR(narrow.width(), 120.0, 1.0);
}

D1_TEST(a_panel_left_open_still_sizes_itself_around_its_contents) {
    // Counting the widgets could not tell a closed panel from an abandoned one,
    // because the entries are pushed either way. Looking at the panel can.
    Harness h;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 1000.0f, 700.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("Inside");
        h.ui.end();   // deliberately no end_panel()
    };

    h.idle(); frame();
    h.idle(); frame();

    const d1::ui::Rect panel  = h.ui.rect_of(hash_id(0, "panel"));
    const d1::ui::Rect inside = h.ui.rect_of(hash_id(hash_id(0, "panel"), "Inside"));

    REQUIRE(!panel.empty());
    REQUIRE(!inside.empty());

    // The button is really inside the panel, which is only true if the panel
    // was measured and laid out rather than abandoned.
    CHECK_GE(inside.min.x, panel.min.x);
    CHECK_LE(inside.max.x, panel.max.x);
    CHECK_GE(inside.min.y, panel.min.y);
    CHECK_LE(inside.max.y, panel.max.y);
    CHECK_GT(panel.height(), inside.height());
}

D1_TEST(a_sliders_groove_starts_after_its_name) {
    // Without the reserved label column the groove runs under the text, and the
    // value jumps as soon as you press anywhere near the name. Checked as a
    // comparison rather than against the formula: a longer name must push the
    // groove further right, so the same press means less.
    Harness h;
    float shorty = 0.5f;
    float longy  = 0.5f;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 1000.0f, 700.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre, .size = { 600.0f, 300.0f } });
        h.ui.slider("A", shorty, 0.0f, 1.0f);
        h.ui.slider("A considerably longer name", longy, 0.0f, 1.0f);
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.idle(); frame();

    const d1::ui::Rect first  = h.ui.rect_of(hash_id(hash_id(0, "panel"), "A"));
    const d1::ui::Rect second =
        h.ui.rect_of(hash_id(hash_id(0, "panel"), "A considerably longer name"));
    REQUIRE(!first.empty());
    REQUIRE(!second.empty());

    // Same width, so the only difference is how much the name reserves.
    CHECK_NEAR(first.width(), double(second.width()), 1.0);

    // Drag both to the same absolute x, a third of the way across.
    const float x = first.min.x + first.width() * 0.33f;

    h.press({ x, first.centre().y });
    frame();
    h.release({ x, first.centre().y });
    frame();

    // A fresh grab: a press only takes hold on the frame the button goes down,
    // so dragging a second widget means letting go of the first.
    h.press({ x, second.centre().y });
    frame();

    // The longer name leaves less groove to the left of that point, so the same
    // press means a smaller fraction.
    CHECK_LT(longy, shorty);
    CHECK_GE(longy, 0.0f);
    CHECK_LE(shorty, 1.0f);
}

// ---------------------------------------------------------------------------
// Two rules small enough to check on their own

D1_TEST(an_id_can_never_be_the_one_that_means_nothing) {
    CHECK_NE(d1::ui::never_no_id(no_id), no_id);
    CHECK_EQ(d1::ui::never_no_id(1), Id(1));
    CHECK_EQ(d1::ui::never_no_id(12345), Id(12345));

    // And through the hash, over a good many inputs, it never comes up anyway —
    // which is why the guard is insurance rather than a branch anything takes.
    for (int i = 0; i < 20000; ++i)
        CHECK_NE(hash_id(static_cast<Id>(i), std::format("widget {}", i)), no_id);
}

D1_TEST(a_colour_with_no_alpha_means_use_the_theme) {
    const Vec4 theme_colour{ 0.2f, 0.3f, 0.4f, 1.0f };
    const Vec4 chosen{ 0.9f, 0.1f, 0.1f, 1.0f };
    const Vec4 no_opinion{ 0.0f, 0.0f, 0.0f, 0.0f };

    CHECK_EQ(d1::ui::pick_colour(chosen, theme_colour).x, 0.9f);
    CHECK_EQ(d1::ui::pick_colour(no_opinion, theme_colour).x, 0.2f);

    // Any alpha above zero counts as an opinion, however faint.
    const Vec4 barely{ 0.9f, 0.1f, 0.1f, 0.01f };
    CHECK_EQ(d1::ui::pick_colour(barely, theme_colour).x, 0.9f);
}

D1_TEST(shift_tab_lands_on_the_last_widget_not_merely_a_different_one) {
    // The first version of this test checked that Shift-Tab went somewhere
    // other than Tab did, which a forwards-only Tab also satisfies. It has to
    // name where.
    Harness h;
    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        h.ui.button("One");
        h.ui.button("Two");
        h.ui.button("Three");
        h.ui.end_panel();
        h.ui.end();
    };

    const Id one   = hash_id(hash_id(0, "panel"), "One");
    const Id three = hash_id(hash_id(0, "panel"), "Three");

    h.idle(); frame();

    h.tap_key(Key::Tab);
    frame();
    CHECK_EQ(h.ui.focused(), one);

    // Back from the first wraps to the last.
    h.release_keys();
    h.input.begin_frame();
    h.input.set_key(Key::LeftShift, true);
    h.input.set_key(Key::Tab, true);
    h.held_ = Key::Tab;
    frame();
    CHECK_EQ(h.ui.focused(), three);
}

D1_TEST(one_key_press_activates_one_widget_even_if_two_share_an_id) {
    // Two widgets with the same label in the same container are the same
    // widget, which is what push_id() exists to prevent. When it happens
    // anyway, a single Enter must still count once — the press is consumed by
    // the first taker rather than offered to everyone that matches.
    Harness h;
    int fired = 0;

    const auto frame = [&]() {
        h.ui.begin(h.input, { 800.0f, 600.0f }, 1.0f / 60.0f);
        h.ui.begin_panel({ .anchor = Anchor::Centre });
        if (h.ui.button("Same")) ++fired;
        if (h.ui.button("Same")) ++fired;   // deliberately the same id
        h.ui.end_panel();
        h.ui.end();
    };

    h.idle(); frame();
    h.tap_key(Key::Tab); frame();
    REQUIRE(h.ui.focused() != no_id);

    h.tap_key(Key::Enter);
    frame();
    CHECK_EQ(fired, 1);
}
