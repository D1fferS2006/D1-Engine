// d1/ui/context.h
//
// What it does: the interface a **player** sees — panels, buttons, toggles,
// sliders, labels, bars and images — drawn with our own renderers.
//
// **This is not Dear ImGui and may never become it.** ImGui is developer
// tooling: stats overlays, tweakable values, inspector windows. Anything a
// player sees is ours, drawn with [`ShapeRenderer`](../render2d/shape_renderer.h),
// [`Text`](../render2d/text.h) and [`SpriteBatch`](../render2d/sprite_batch.h).
// If the two ever blur, the rule has been broken — see README.md, "The ImGui line".
//
// ---------------------------------------------------------------------------
// Immediate mode, and the one piece of state that survives a frame
//
// There are no widget objects. Every frame you call the UI, and it draws and
// answers in the same breath:
//
//     ui.begin(input, { width, height }, dt);
//
//     ui.begin_panel({ .anchor = ui::Anchor::Centre, .title = "Paused" });
//         if (ui.button("Resume"))  paused = false;
//         if (ui.button("Options")) screen = Screen::Options;
//         ui.slider("Volume", volume, 0.0f, 1.0f);
//         ui.toggle("Fullscreen", fullscreen);
//         if (ui.button("Quit")) window.request_close();
//     ui.end_panel();
//
//     ui.end();
//     ui.flush(view_projection, width, height);
//
// Nothing has to be kept in sync, because nothing is kept: the UI is rebuilt
// from the game's own variables every frame, so it cannot disagree with them.
//
// It was chosen over a retained widget tree for a reason specific to this
// codebase rather than a general one. A retained UI is a tree of widgets with
// `virtual void draw()`, and the style rule bans inheritance hierarchies and
// RTTI; writing one without virtuals means a tagged union and a switch, which
// is the "clever abstraction" the same rule excludes. Immediate mode needs
// neither.
//
// What it does need is somewhere to keep the few things that genuinely must
// outlive a frame — which widget the pointer is over, how far through its fade
// it is, which one has the focus, and **where each widget was last frame**. So
// there is a small store keyed by widget id. It is about fifty lines and it is
// what every shipped immediate-mode UI has inside it.
//
// ---------------------------------------------------------------------------
// Layout is deferred, which is why a panel can size itself
//
// A widget call does not draw anything. It appends an item, and returns its
// answer. Only `end()` knows the whole tree, and that is when positions are
// worked out and drawing is queued. That is what lets a panel be exactly as
// big as the five buttons inside it without anyone saying how big that is.
//
// It costs one honest thing: **a widget is hit-tested against where it was
// last frame.** For a menu that sits still this is invisible. For a layout that
// moves every frame it can mis-click, and the answer is to give that widget a
// fixed size, which removes the lag entirely. The rectangle used comes from the
// same retained store as the hover fades, so it costs no extra memory.
//
// ---------------------------------------------------------------------------
// Drawing: shapes first, then text, once per window layer
//
// Shapes and text go to two different renderers with two different flushes, so
// text always lands on top of shapes. For ordinary widgets that is exactly
// right. It breaks for anything that floats — a popup opening over a panel
// would be drawn *under* that panel's label — so items carry a **window layer**
// and `flush()` walks the layers in order, emitting shapes then text for each.
// A flush was measured at 4.3 us in step 13, so three layers is about 26 us,
// which is under a tenth of a percent of a frame.
//
// ---------------------------------------------------------------------------
// Keyboard and gamepad are not an afterthought
//
// Tab and Shift-Tab walk the linear order; the arrow keys, the d-pad and the
// left stick move by geometry; Enter, Space and the pad's A button activate
// whatever has the focus. The linear order is what makes this complete:
// directional movement alone strands widgets in 1.1% of layouts, proved before
// any of this was written — see [layout.h](layout.h).
//
// How it connects: needs `platform/Input`, and `render2d`'s shape renderer,
// sprite batch, glyph atlas and font. It owns none of them — they are passed in
// at `create()`, because a game already has them and two of anything on one GPU
// is two of everything.

#pragma once

#include "d1/math/mat.h"
#include "d1/math/vec.h"
#include "d1/platform/input.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"
#include "d1/ui/layout.h"
#include "d1/ui/theme.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace d1::ui {

// What tells one widget from another between frames. Made from the widget's
// label and the container it sits in, so two buttons called "Apply" on
// different panels are different widgets, and the same button is the same one
// next frame even though nothing about it was kept.
using Id = std::uint64_t;

inline constexpr Id no_id = 0;

// Folds away the one value a widget id may not take. `no_id` means "nothing is
// focused", so a widget that hashed to it would be indistinguishable from
// nothing at all — a silent and very confusing failure. Its own function so
// that the rule can be checked directly; through `hash_id` it is unreachable,
// since no input anyone can find hashes to exactly zero.
Id never_no_id(Id hash);

// The hash behind widget ids. Exposed because `push_id()` needs it and because
// a caller looping over a list has to mix in something of its own.
Id hash_id(Id seed, std::string_view text);

// Which colour wins when a widget names one and the theme also has one: an
// alpha of zero means "no opinion, use the theme". A colour a game actually
// wants invisible is a colour it should not be drawing, so zero alpha is free
// to mean something else.
Vec4 pick_colour(Vec4 override_colour, Vec4 theme_colour);

// Which pass a widget is drawn in. Everything in a lower layer is drawn, shapes
// and text alike, before anything in a higher one — so a popup covers the panel
// beneath it, labels included.
enum class Window {
    Base,
    Popup,
    Tooltip,
    Count,
};

// How a panel is placed and drawn.
struct PanelStyle {
    Anchor anchor = Anchor::Centre;
    Vec2   margin{ 24.0f, 24.0f };

    // Zero on an axis means "as big as the contents need". A fixed size makes
    // the panel's own hit rectangle exact on the first frame rather than the
    // second.
    Vec2 size{ 0.0f, 0.0f };

    // Drawn above the contents, at the theme's title size. Empty draws none.
    std::string_view title{};

    // Darkens everything behind the panel, which is what makes a pause menu
    // read as modal rather than as a floating box.
    bool dim_behind = false;

    Window window = Window::Base;

    // Overrides the theme for this panel only. Alpha of zero means "use the
    // theme", which is why it is not simply the theme's value copied in.
    Vec4 background{ 0.0f, 0.0f, 0.0f, 0.0f };
};

// The knobs a single widget can turn without touching the theme.
struct WidgetStyle {
    // Alpha zero means "use the theme's colour". A colour a game actually wants
    // to be invisible is a colour it should not be drawing.
    Vec4 colour{ 0.0f, 0.0f, 0.0f, 0.0f };
    Vec4 text_colour{ 0.0f, 0.0f, 0.0f, 0.0f };

    // Zero means the theme's control height; zero width means fill the row.
    Vec2 size{ 0.0f, 0.0f };

    // A disabled widget draws dimmed, never becomes hot, never takes focus and
    // always answers false. One flag rather than the caller wrapping every
    // call in an `if`, because the second form makes the control vanish.
    bool enabled = true;

    Align text_align = Align::Centre;
};

struct LabelStyle {
    Vec4  colour{ 0.0f, 0.0f, 0.0f, 0.0f };
    float size  = 0.0f;   // zero means the theme's text size
    Align align = Align::Start;
    bool  dim   = false;
};

// ---------------------------------------------------------------------------

class Context {
public:
    Context() = default;

    // Borrows the renderers; it does not own or create them. A game already has
    // a shape renderer and a sprite batch, and a second of either would be a
    // second shader, a second buffer and a second flush for no gain.
    bool create(render2d::ShapeRenderer* shapes, render2d::SpriteBatch* batch,
                render2d::GlyphAtlas* atlas, const render2d::Font* font);

    bool ok() const { return shapes_ != nullptr && batch_ != nullptr && atlas_ != nullptr &&
                             font_ != nullptr; }

    Theme&       theme() { return theme_; }
    const Theme& theme() const { return theme_; }
    void         set_theme(const Theme& theme) { theme_ = theme; }

    // ------------------------------------------------------------- a frame
    //
    // `screen` is the size the UI lays out in, which is the window in pixels
    // under ortho_2d(). `dt` drives the hover and press fades.
    void begin(const Input& input, Vec2 screen, float dt);

    // Resolves every rectangle and queues the drawing. Nothing has reached a
    // renderer before this.
    void end();

    // Hands the queued drawing to the renderers, lowest window layer first.
    // Separate from end() so that a game can put something of its own between
    // the two, and so that end()'s work can be measured on its own.
    void flush(const Mat4& view_projection, int viewport_width, int viewport_height);

    // ---------------------------------------------------------- containers
    void begin_panel(const PanelStyle& style = {});
    void end_panel();

    // Lay the next few widgets out side by side instead of stacked. Spacing
    // below zero means the theme's.
    void begin_row(float spacing = -1.0f);
    void end_row();
    void begin_column(float spacing = -1.0f);
    void end_column();

    // ------------------------------------------------------------- widgets
    void label(std::string_view text, const LabelStyle& style = {});
    void title(std::string_view text);

    // True on the frame the button is released with the pointer still on it —
    // which is what lets a player press, think better of it, and slide off.
    bool button(std::string_view text, const WidgetStyle& style = {});

    // Both take the game's own variable by reference and write through it, and
    // return whether they changed it this frame. The reference is used only
    // during the call and never kept, which is what makes this safe where
    // `Tween` deliberately refused a pointer: a tween holds one across frames,
    // and this does not.
    bool toggle(std::string_view text, bool& value, const WidgetStyle& style = {});
    bool slider(std::string_view text, float& value, float lo, float hi,
                const WidgetStyle& style = {});

    // Shows a fraction without being interactive: health, loading, a cooldown.
    void progress(float fraction, std::string_view text = {}, const WidgetStyle& style = {});

    void image(const gfx::Texture2D& texture, Vec2 size, Vec4 uv_rect = { 0, 0, 1, 1 });

    // Empty room. A size of zero grows to fill whatever is left, which is how
    // a row is pushed apart or a column's contents pinned to the bottom.
    void spacer(float size = 0.0f);

    // A line across the container, for separating groups.
    void separator();

    // ---------------------------------------------------------------- ids
    //
    // Two widgets with the same label in the same container would otherwise be
    // the same widget. Push something that tells them apart — a loop index, an
    // entity id — around the group.
    void push_id(std::uint64_t salt);
    void push_id(std::string_view salt);
    void pop_id();

    // --------------------------------------------------------------- focus
    Id   focused() const { return focused_; }
    void set_focus(Id id) { focused_ = id; }
    void clear_focus() { focused_ = no_id; }

    // Whether the UI has the pointer or the keys this frame, so the game can
    // leave them alone. The same idea, and the same reason, as
    // `DebugUI::wants_mouse()` — a panel nobody can see must not eat a click,
    // and one you can see must.
    bool wants_mouse() const { return wants_mouse_; }
    bool wants_keyboard() const { return wants_keyboard_; }

    // Where a widget actually ended up, or an empty rectangle if it has not
    // been drawn yet. Read-only, and valid from the end of the frame that drew
    // it until the end of the next one.
    //
    // It exists because of the holes it closes. Every test of this file could
    // count the widgets a screen produced but not look at where they were, so
    // three real layout bugs — a button sizing itself along the wrong axis, a
    // row reserving its own width as height, and a container refusing to
    // stretch — were all found by looking at a screenshot rather than by the
    // suite, and all three survived mutation testing afterwards. Counting is
    // not seeing; `SpriteBatch::queued_sprites()` exists for the same reason.
    Rect rect_of(Id id) const;

    // ------------------------------------------------------------ counters
    size_t widgets() const { return entries_.size(); }
    size_t last_shapes() const { return last_shapes_; }
    size_t last_glyphs() const { return last_glyphs_; }
    size_t tracked() const { return state_.size(); }

    // Draws every widget's rectangle over the top. The one debug aid that
    // belongs in the UI itself rather than in an example: a layout that is
    // wrong looks like a layout that is right until you can see the boxes.
    void set_show_layout(bool show) { show_layout_ = show; }
    bool show_layout() const { return show_layout_; }

private:
    // What one thing in the tree is. Widgets and containers are the same kind
    // of entry, which is what lets a row be laid out inside a column without
    // either of them knowing about the other — and it means the entry list is
    // also the draw list, in call order, rather than a second list to keep in
    // step with the first.
    enum class Kind {
        Container, Panel, Label, Button, Toggle, Slider, Progress, Image, Spacer, Separator,
    };

    struct Entry {
        Kind kind = Kind::Container;
        Id   id   = no_id;

        Item   item;               // what it asked for
        Rect   rect;               // where it ended up, filled in by resolve()
        Window window = Window::Base;

        // A linked list, not a contiguous run. Entries are appended in call
        // order, so a container's children are *interleaved* with its
        // grandchildren — a panel holding a row holding two buttons lays them
        // out as entries 0, 1, 2, 3 with the panel's own children being 1 and
        // 4. Walking `first_child + i` therefore lays out somebody else's
        // widget, which is what it did until `rect_of()` made it visible.
        int first_child  = -1;     // into entries_, or -1
        int last_child   = -1;     // so appending is O(1)
        int next_sibling = -1;
        int child_count  = 0;
        int parent       = -1;

        LayoutParams params;       // containers and panels only

        // Text lives in one per-frame arena rather than a string per widget: a
        // string_view into the caller's argument would dangle the moment a
        // label is built with std::format, and a std::string per widget is an
        // allocation per widget per frame.
        size_t text_offset = 0;
        size_t text_length = 0;

        Vec4  colour{ 0.0f, 0.0f, 0.0f, 0.0f };
        Vec4  text_colour{ 0.0f, 0.0f, 0.0f, 0.0f };
        float text_size  = 0.0f;
        Align text_align = Align::Centre;

        // A slider shows its value as well as its name, so it carries a second
        // piece of text. Two offsets rather than a second arena: the text all
        // lives in one buffer either way.
        size_t value_offset = 0;
        size_t value_length = 0;

        float fraction = 0.0f;     // slider and progress
        bool  flag     = false;    // toggle
        bool  enabled  = true;

        // Captured when the widget was called, because that is when the state
        // store was consulted. Drawing happens later and must not consult it
        // again, or a widget would light up on the frame after it was hovered.
        float hover   = 0.0f;
        float press   = 0.0f;
        bool  focused = false;

        const gfx::Texture2D* texture = nullptr;
        Vec4                  uv_rect{ 0, 0, 1, 1 };

        bool dim_behind = false;
        bool bordered   = false;
    };

    // The little that has to outlive a frame.
    struct State {
        Rect  rect;             // where it was last frame — what hit-testing uses
        float hover = 0.0f;     // 0..1
        float press = 0.0f;
        int   frame = 0;        // last frame it was seen, so stale ones can go
    };

    struct Interaction {
        bool  hovered   = false;
        bool  held      = false;
        bool  activated = false;
        bool  focused   = false;
        float hover     = 0.0f;
        float press     = 0.0f;
    };

    Id   make_id(std::string_view text) const;

    // Turns a widget's natural width and height into the two extents the
    // container it is actually in wants. Without this a button sets its
    // *height* along the axis whatever that axis is, so the same button is the
    // right shape in a column and 36 pixels wide in a row.
    void size_entry(Entry& entry, Vec2 natural) const;
    Axis current_axis() const;
    int  push_entry(Entry entry);
    void close_container();
    void resolve(int entry, Rect bounds);
    void draw_shapes(int entry);
    void draw_text(int entry);
    Interaction interact(Id id, const WidgetStyle& style, Rect* out_rect);
    std::string_view entry_text(const Entry& entry) const;
    size_t add_text(std::string_view text);
    float  measure_text_width(std::string_view text, float size) const;

    render2d::ShapeRenderer* shapes_ = nullptr;
    render2d::SpriteBatch*   batch_  = nullptr;
    render2d::GlyphAtlas*    atlas_  = nullptr;
    const render2d::Font*    font_   = nullptr;

    Theme theme_;

    std::vector<Entry> entries_;
    std::vector<int>   stack_;        // open containers, innermost last
    std::string        text_arena_;
    std::vector<Id>    id_stack_;

    // Built during the frame, and used by the *next* frame's navigation — the
    // same one-frame rule that hit-testing follows, and for the same reason:
    // nothing knows where anything is until end().
    std::vector<Id>   focus_order_;
    std::vector<Id>   previous_focus_order_;
    std::vector<Rect> previous_focus_rects_;

    std::unordered_map<Id, State> state_;

    // Scratch, kept between frames so that a settled UI allocates nothing.
    std::vector<Item> scratch_items_;
    std::vector<Rect> scratch_rects_;
    std::vector<render2d::PlacedGlyph> glyph_scratch_;

    Vec2  screen_{ 0.0f, 0.0f };
    Vec2  pointer_{ 0.0f, 0.0f };
    float dt_    = 0.0f;
    int   frame_ = 0;

    bool pointer_down_     = false;
    bool pointer_pressed_  = false;
    bool pointer_released_ = false;

    Id hot_     = no_id;
    Id active_  = no_id;
    Id focused_ = no_id;

    // What the focus is being asked to do this frame, worked out once in
    // begin() so that every widget sees the same answer.
    bool nav_activate_ = false;

    bool wants_mouse_    = false;
    bool wants_keyboard_ = false;
    bool show_layout_    = false;

    size_t last_shapes_ = 0;
    size_t last_glyphs_ = 0;
};

}  // namespace d1::ui
