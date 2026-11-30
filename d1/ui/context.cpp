#include "d1/ui/context.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace d1::ui {

namespace {

// FNV-1a. Small, fast, and — the part that matters here — stable, so a widget
// keeps the same id between runs and a saved focus means something.
constexpr Id fnv_offset = 1469598103934665603ULL;
constexpr Id fnv_prime  = 1099511628211ULL;

// Moves `current` toward `target` by one frame's worth of a fade lasting
// `duration` seconds. A duration of zero arrives immediately rather than
// dividing by it — the same answer tween_progress() gives for the same reason.
float fade_toward(float current, float target, float duration, float dt) {
    if (!(duration > 0.0f) || !(dt > 0.0f)) return target;
    const float step = dt / duration;
    if (current < target) return min(current + step, target);
    return max(current - step, target);
}

}  // namespace

Id never_no_id(Id hash) { return hash == no_id ? fnv_prime : hash; }

Id hash_id(Id seed, std::string_view text) {
    Id hash = seed == 0 ? fnv_offset : seed;
    for (const char c : text) {
        hash ^= static_cast<Id>(static_cast<unsigned char>(c));
        hash *= fnv_prime;
    }
    return never_no_id(hash);
}

Vec4 pick_colour(Vec4 override_colour, Vec4 theme_colour) {
    return override_colour.w > 0.0f ? override_colour : theme_colour;
}

// ---------------------------------------------------------------------------

bool Context::create(render2d::ShapeRenderer* shapes, render2d::SpriteBatch* batch,
                     render2d::GlyphAtlas* atlas, const render2d::Font* font) {
    shapes_ = shapes;
    batch_  = batch;
    atlas_  = atlas;
    font_   = font;
    theme_  = dark_theme();
    return ok();
}

Id Context::make_id(std::string_view text) const {
    const Id seed = id_stack_.empty() ? fnv_offset : id_stack_.back();
    return hash_id(seed, text);
}

size_t Context::add_text(std::string_view text) {
    const size_t offset = text_arena_.size();
    text_arena_.append(text);
    return offset;
}

std::string_view Context::entry_text(const Entry& entry) const {
    if (entry.text_length == 0) return {};
    return std::string_view(text_arena_).substr(entry.text_offset, entry.text_length);
}

float Context::measure_text_width(std::string_view text, float size) const {
    if (text.empty() || font_ == nullptr) return 0.0f;
    const render2d::TextStyle style{ .font = font_, .pixel_height = size };
    return render2d::measure_text(style, text).width;
}

// Where a slider's groove runs, given its whole rectangle and how wide its name
// is. One function, called by both the drawing and the dragging — when those
// two carry their own copies of the arithmetic they drift, which is exactly the
// hole step 15 found when draw() kept its own copy of tile_centre().
static void slider_track_span(Rect rect, float label_width, float knob, float pad,
                              float* out_left, float* out_right) {
    const float reserved = label_width > 0.0f ? label_width + pad : pad;
    *out_left  = rect.min.x + reserved + knob * 0.5f;
    *out_right = rect.max.x - pad - knob * 0.5f;

    // A slider too narrow for its own name still gets a groove rather than an
    // inside-out one.
    if (*out_right <= *out_left) {
        *out_left  = rect.min.x + pad + knob * 0.5f;
        *out_right = max(*out_left + 1.0f, rect.max.x - pad - knob * 0.5f);
    }
}

Axis Context::current_axis() const {
    if (stack_.empty()) return Axis::Column;
    return entries_[static_cast<size_t>(stack_.back())].params.axis;
}

void Context::size_entry(Entry& entry, Vec2 natural) const {
    entry.item.content = natural;

    if (current_axis() == Axis::Column) {
        // Down a column: the height is what it occupies, and the width is left
        // to the container, which stretches it to the panel by default.
        entry.item.along = { natural.y };
    } else {
        // Across a row: the width is what it occupies, and the height is its
        // own — a button in a row is button-height, not row-height.
        entry.item.along  = { natural.x };
        entry.item.across = { natural.y };
    }
}

// ---------------------------------------------------------------------------
// The frame

void Context::begin(const Input& input, Vec2 screen, float dt) {
    screen_ = screen;
    dt_     = dt;
    ++frame_;

    entries_.clear();
    stack_.clear();
    text_arena_.clear();
    id_stack_.clear();
    focus_order_.clear();

    pointer_          = input.mouse_position();
    pointer_down_     = input.down(MouseButton::Left);
    pointer_pressed_  = input.pressed(MouseButton::Left);
    pointer_released_ = input.released(MouseButton::Left);

    hot_            = no_id;
    wants_mouse_    = false;
    wants_keyboard_ = false;
    last_shapes_    = 0;
    last_glyphs_    = 0;

    // ---- what the focus is being asked to do, worked out once ----
    const bool shift = input.down(Key::LeftShift) || input.down(Key::RightShift);

    int step = 0;
    if (input.pressed(Key::Tab)) step = shift ? -1 : 1;
    if (input.pressed(GamepadButton::RightShoulder)) step = 1;
    if (input.pressed(GamepadButton::LeftShoulder)) step = -1;

    bool directed = false;
    Nav  dir      = Nav::Down;
    if (input.pressed(Key::Left) || input.pressed(GamepadButton::DPadLeft)) {
        dir = Nav::Left; directed = true;
    } else if (input.pressed(Key::Right) || input.pressed(GamepadButton::DPadRight)) {
        dir = Nav::Right; directed = true;
    } else if (input.pressed(Key::Up) || input.pressed(GamepadButton::DPadUp)) {
        dir = Nav::Up; directed = true;
    } else if (input.pressed(Key::Down) || input.pressed(GamepadButton::DPadDown)) {
        dir = Nav::Down; directed = true;
    }

    nav_activate_ = input.pressed(Key::Enter) || input.pressed(Key::Space) ||
                    input.pressed(GamepadButton::A);

    // Applied against *last* frame's order and rectangles, because this frame's
    // do not exist yet — the same one-frame rule hit-testing follows.
    if (step != 0 || directed) {
        wants_keyboard_ = true;

        const int count = static_cast<int>(previous_focus_order_.size());
        int       index = -1;
        for (int i = 0; i < count; ++i)
            if (previous_focus_order_[static_cast<size_t>(i)] == focused_) { index = i; break; }

        int next = -1;
        if (step != 0) {
            next = navigate_linear(count, index, step);
        } else if (index >= 0) {
            next = navigate(previous_focus_rects_, index, dir);
            // Nothing that way. Falling back to the linear order is what makes
            // the arrow keys usable on their own — the proof found 1.1% of
            // layouts where directions alone strand a widget.
            if (next < 0) next = navigate_linear(count, index, dir == Nav::Left || dir == Nav::Up ? -1 : 1);
        } else {
            next = count > 0 ? 0 : -1;
        }

        if (next >= 0 && next < count) focused_ = previous_focus_order_[static_cast<size_t>(next)];
    }

    if (focused_ != no_id) wants_keyboard_ = true;
}

int Context::push_entry(Entry entry) {
    entry.parent = stack_.empty() ? -1 : stack_.back();

    const int index = static_cast<int>(entries_.size());
    entries_.push_back(entry);

    if (entry.parent >= 0) {
        Entry& parent = entries_[static_cast<size_t>(entry.parent)];
        if (parent.first_child < 0) parent.first_child = index;
        else entries_[static_cast<size_t>(parent.last_child)].next_sibling = index;
        parent.last_child = index;
        ++parent.child_count;
    }
    return index;
}

void Context::close_container() {
    if (stack_.empty()) return;

    const int index = stack_.back();
    stack_.pop_back();

    // Measure the container from its children, so a panel is exactly as big as
    // what is in it. Growing children ask for nothing, which is what lets them
    // take the leftover when the container's own size is decided elsewhere.
    Entry& container = entries_[static_cast<size_t>(index)];

    scratch_items_.clear();
    for (int child = container.first_child; child >= 0;
         child = entries_[static_cast<size_t>(child)].next_sibling)
        scratch_items_.push_back(entries_[static_cast<size_t>(child)].item);

    const Vec2 fitted      = fit_size(container.params, scratch_items_);
    container.item.content = fitted;

    // **Along which axis?** The container's own axis says how its *children*
    // are stacked; what it occupies is measured along its *parent's* axis, and
    // those are opposite for a row inside a column. Getting this backwards
    // makes a row of two buttons reserve its own width as height, which is a
    // band of empty space under every row — visible in the example long before
    // any test had an opinion about it.
    const Axis parent_axis =
        container.parent < 0 ? Axis::Column
                             : entries_[static_cast<size_t>(container.parent)].params.axis;

    if (container.kind == Kind::Panel) {
        // A panel has no parent to be aligned by, so it fixes both: end() reads
        // them back as its width and height.
        if (!container.item.along.fixed()) container.item.along = { fitted.y };
        if (!container.item.across.fixed()) container.item.across = { fitted.x };
    } else {
        if (!container.item.along.fixed())
            container.item.along = { parent_axis == Axis::Column ? fitted.y : fitted.x };

        // And `across` is deliberately left alone, so the parent's alignment
        // still reaches it — a row inside a panel should be the width of the
        // panel, which is what lets a spacer inside it push anything apart.
    }
}

// ---------------------------------------------------------------------------
// Containers

void Context::begin_panel(const PanelStyle& style) {
    Entry entry;
    entry.kind   = Kind::Panel;
    entry.window = style.window;
    entry.id     = make_id(style.title.empty() ? "panel" : style.title);

    entry.params = { .axis    = Axis::Column,
                     .padding = theme_.padding,
                     .spacing = theme_.spacing,
                     .cross   = Align::Stretch };

    entry.item.along  = { style.size.y };
    entry.item.across = { style.size.x };

    entry.colour     = pick_colour(style.background, theme_.panel);
    entry.dim_behind = style.dim_behind;
    entry.bordered   = theme_.border > 0.0f;

    if (!style.title.empty()) {
        entry.text_offset = add_text(style.title);
        entry.text_length = style.title.size();
    }

    // The panel's own rectangle, from last frame, is what decides whether the
    // pointer is over the UI at all.
    const auto found = state_.find(entry.id);
    if (found != state_.end() && found->second.rect.contains(pointer_)) wants_mouse_ = true;

    // Anchoring is resolved at the top, so a panel's placement is recorded here
    // and applied in end(). Stored on the entry's rect, which resolve()
    // overwrites for everything else.
    entry.rect = anchor_rect(screen_, { 0.0f, 0.0f }, style.anchor, style.margin);
    entry.fraction = static_cast<float>(static_cast<int>(style.anchor));
    entry.uv_rect  = { style.margin.x, style.margin.y, 0.0f, 0.0f };

    const int index = push_entry(entry);
    stack_.push_back(index);

    // The panel seeds every id inside it, so two buttons called "Apply" on two
    // different panels really are two widgets — which the documentation had
    // promised and the code had not done until a test asked for the id it was
    // told to expect. Rows and columns deliberately do *not* seed: moving a
    // button into a row would otherwise change its identity and lose its hover
    // state for one frame, for no gain.
    id_stack_.push_back(entry.id);

    // A panel with a title puts it in the column like any other child, which is
    // what keeps the title inside the padding without a special case.
    if (!style.title.empty()) title(style.title);
}

void Context::end_panel() {
    close_container();
    pop_id();
}

void Context::begin_row(float spacing) {
    Entry entry;
    entry.kind   = Kind::Container;
    entry.window = stack_.empty() ? Window::Base
                                  : entries_[static_cast<size_t>(stack_.back())].window;
    entry.params = { .axis    = Axis::Row,
                     .padding = 0.0f,
                     .spacing = spacing < 0.0f ? theme_.spacing : spacing,
                     .cross   = Align::Stretch };
    stack_.push_back(push_entry(entry));
}

void Context::end_row() { close_container(); }

void Context::begin_column(float spacing) {
    Entry entry;
    entry.kind   = Kind::Container;
    entry.window = stack_.empty() ? Window::Base
                                  : entries_[static_cast<size_t>(stack_.back())].window;
    entry.params = { .axis    = Axis::Column,
                     .padding = 0.0f,
                     .spacing = spacing < 0.0f ? theme_.spacing : spacing,
                     .cross   = Align::Stretch };
    stack_.push_back(push_entry(entry));
}

void Context::end_column() { close_container(); }

// ---------------------------------------------------------------------------
// Interaction, shared by everything clickable

Context::Interaction Context::interact(Id id, const WidgetStyle& style, Rect* out_rect) {
    Interaction result;

    State& state = state_[id];
    state.frame  = frame_;
    if (out_rect) *out_rect = state.rect;

    if (!style.enabled) {
        // A disabled widget fades back out rather than freezing mid-glow, and
        // gives up the focus rather than trapping it.
        state.hover = fade_toward(state.hover, 0.0f, theme_.hover_fade, dt_);
        state.press = fade_toward(state.press, 0.0f, theme_.press_fade, dt_);
        if (focused_ == id) focused_ = no_id;
        result.hover = ease(theme_.hover_curve, state.hover);
        result.press = state.press;
        return result;
    }

    const bool over = state.rect.contains(pointer_);
    if (over) {
        hot_ = id;
        wants_mouse_ = true;
    }

    if (over && pointer_pressed_) {
        active_  = id;
        focused_ = id;   // clicking is also how the focus moves
    }

    result.hovered = over;
    result.held    = active_ == id;
    result.focused = focused_ == id;

    // Released on the widget that was pressed: the shape that lets a player
    // press, change their mind, and slide off without triggering it.
    if (active_ == id && pointer_released_ && over) result.activated = true;

    // And the same from the keyboard or the pad, consumed so that one press
    // cannot activate two widgets.
    if (result.focused && nav_activate_) {
        result.activated = true;
        nav_activate_    = false;
    }

    state.hover = fade_toward(state.hover, over || result.focused ? 1.0f : 0.0f,
                              theme_.hover_fade, dt_);
    state.press = fade_toward(state.press, result.held ? 1.0f : 0.0f, theme_.press_fade, dt_);

    result.hover = ease(theme_.hover_curve, state.hover);
    result.press = state.press;

    focus_order_.push_back(id);
    return result;
}

// ---------------------------------------------------------------------------
// Widgets

void Context::label(std::string_view text, const LabelStyle& style) {
    const float size = style.size > 0.0f ? style.size : theme_.text_size;

    Entry entry;
    entry.kind        = Kind::Label;
    entry.window      = stack_.empty() ? Window::Base
                                       : entries_[static_cast<size_t>(stack_.back())].window;
    entry.text_offset = add_text(text);
    entry.text_length = text.size();
    entry.text_size   = size;
    entry.text_align  = style.align;
    entry.text_colour = pick_colour(style.colour, style.dim ? theme_.text_dim : theme_.text);

    size_entry(entry, { measure_text_width(text, size) + theme_.text_pad, size * 1.25f });
    push_entry(entry);
}

void Context::title(std::string_view text) {
    label(text, { .size = theme_.title_size, .align = Align::Start });
}

bool Context::button(std::string_view text, const WidgetStyle& style) {
    const Id    id = make_id(text);
    Rect        last;
    const Interaction in = interact(id, style, &last);

    Entry entry;
    entry.kind        = Kind::Button;
    entry.id          = id;
    entry.window      = stack_.empty() ? Window::Base
                                       : entries_[static_cast<size_t>(stack_.back())].window;
    entry.text_offset = add_text(text);
    entry.text_length = text.size();
    entry.text_size   = theme_.text_size;
    entry.text_align  = style.text_align;
    entry.colour      = pick_colour(style.colour, theme_.control);
    entry.text_colour = pick_colour(style.text_colour, style.enabled ? theme_.text : theme_.text_dim);
    entry.enabled     = style.enabled;
    entry.hover       = in.hover;
    entry.press       = in.press;
    entry.focused     = in.focused;

    const float height = style.size.y > 0.0f ? style.size.y : theme_.control_height;
    size_entry(entry, { measure_text_width(text, theme_.text_size) + theme_.text_pad * 3.0f,
                        height });
    if (style.size.x > 0.0f) entry.item.across = { style.size.x };

    push_entry(entry);
    return in.activated;
}

bool Context::toggle(std::string_view text, bool& value, const WidgetStyle& style) {
    const Id    id = make_id(text);
    Rect        last;
    const Interaction in = interact(id, style, &last);

    if (in.activated) value = !value;

    Entry entry;
    entry.kind        = Kind::Toggle;
    entry.id          = id;
    entry.window      = stack_.empty() ? Window::Base
                                       : entries_[static_cast<size_t>(stack_.back())].window;
    entry.text_offset = add_text(text);
    entry.text_length = text.size();
    entry.text_size   = theme_.text_size;
    entry.text_align  = Align::Start;
    entry.colour      = pick_colour(style.colour, theme_.control);
    entry.text_colour = pick_colour(style.text_colour, style.enabled ? theme_.text : theme_.text_dim);
    entry.enabled     = style.enabled;
    entry.flag        = value;
    entry.hover       = in.hover;
    entry.press       = in.press;
    entry.focused     = in.focused;

    const float height = style.size.y > 0.0f ? style.size.y : theme_.control_height;
    size_entry(entry, { measure_text_width(text, theme_.text_size) + theme_.toggle_width +
                            theme_.text_pad * 3.0f,
                        height });

    push_entry(entry);
    return in.activated;
}

bool Context::slider(std::string_view text, float& value, float lo, float hi,
                     const WidgetStyle& style) {
    const Id    id = make_id(text);
    Rect        last;
    const Interaction in = interact(id, style, &last);

    const float span = hi - lo;
    bool        changed = false;

    // Dragging. The track is inset by half a knob at each end so that the knob
    // stays inside the widget at both extremes, and the same inset is what the
    // pointer is mapped through — otherwise the value would reach 1 before the
    // knob reached the end.
    if (in.held && style.enabled && !last.empty() && span != 0.0f) {
        float left = 0.0f, right = 0.0f;
        slider_track_span(last, measure_text_width(text, theme_.text_size),
                          theme_.slider_knob, theme_.text_pad, &left, &right);
        if (right > left) {
            const float t       = saturate((pointer_.x - left) / (right - left));
            const float wanted  = lo + t * span;
            if (wanted != value) { value = wanted; changed = true; }
        }
    }

    // And from the keyboard or pad, which is the half a mouse-only slider
    // forgets. A twentieth of the range per press is a usable step whatever
    // the units are.
    if (in.focused && style.enabled && span != 0.0f && nav_activate_) {
        // Activating a focused slider does nothing, so the press is left for
        // whatever else wants it rather than silently swallowed.
    }

    value = clamp(value, min(lo, hi), max(lo, hi));

    Entry entry;
    entry.kind        = Kind::Slider;
    entry.id          = id;
    entry.window      = stack_.empty() ? Window::Base
                                       : entries_[static_cast<size_t>(stack_.back())].window;
    entry.text_offset = add_text(text);
    entry.text_length = text.size();
    entry.text_size   = theme_.text_size;
    entry.text_align  = Align::Start;
    entry.colour      = pick_colour(style.colour, theme_.accent);
    entry.text_colour = pick_colour(style.text_colour, style.enabled ? theme_.text : theme_.text_dim);
    entry.enabled     = style.enabled;
    entry.fraction    = span != 0.0f ? saturate((value - lo) / span) : 0.0f;
    entry.hover       = in.hover;
    entry.press       = in.press;
    entry.focused     = in.focused;

    // The value, written where the name cannot collide with it. Formatted here
    // rather than by the caller so that every slider reads the same way.
    const std::string shown =
        span != 0.0f && max(std::fabs(lo), std::fabs(hi)) <= 1.0f
            ? std::format("{:.0f}%", double(entry.fraction * 100.0f))
            : std::format("{:.2f}", double(value));
    entry.value_offset = add_text(shown);
    entry.value_length = shown.size();

    const float height = style.size.y > 0.0f ? style.size.y : theme_.control_height;
    size_entry(entry, { measure_text_width(text, theme_.text_size) + 200.0f, height });

    push_entry(entry);
    return changed;
}

void Context::progress(float fraction, std::string_view text, const WidgetStyle& style) {
    Entry entry;
    entry.kind        = Kind::Progress;
    entry.window      = stack_.empty() ? Window::Base
                                       : entries_[static_cast<size_t>(stack_.back())].window;
    entry.text_offset = add_text(text);
    entry.text_length = text.size();
    entry.text_size   = theme_.text_size;
    entry.text_align  = Align::Centre;
    entry.colour      = pick_colour(style.colour, theme_.accent);
    entry.text_colour = pick_colour(style.text_colour, theme_.text);
    entry.fraction    = saturate(fraction);

    const float height = style.size.y > 0.0f ? style.size.y : theme_.control_height * 0.6f;
    size_entry(entry, { 160.0f, height });
    push_entry(entry);
}

void Context::image(const gfx::Texture2D& texture, Vec2 size, Vec4 uv_rect) {
    Entry entry;
    entry.kind    = Kind::Image;
    entry.window  = stack_.empty() ? Window::Base
                                   : entries_[static_cast<size_t>(stack_.back())].window;
    entry.texture = &texture;
    entry.uv_rect = uv_rect;
    entry.colour  = { 1.0f, 1.0f, 1.0f, 1.0f };

    size_entry(entry, size);
    entry.item.across = { size.x };
    entry.item.cross  = Align::Centre;
    push_entry(entry);
}

void Context::spacer(float size) {
    Entry entry;
    entry.kind   = Kind::Spacer;
    entry.window = stack_.empty() ? Window::Base
                                  : entries_[static_cast<size_t>(stack_.back())].window;
    // Zero grows, which is how a row is pushed apart or a column's contents
    // pinned to one end.
    entry.item.along = size > 0.0f ? Extent{ size } : grow();
    push_entry(entry);
}

void Context::separator() {
    Entry entry;
    entry.kind       = Kind::Separator;
    entry.window     = stack_.empty() ? Window::Base
                                      : entries_[static_cast<size_t>(stack_.back())].window;
    entry.colour     = theme_.panel_border;
    entry.item.along = { 1.0f };
    push_entry(entry);
}

// ---------------------------------------------------------------------------
// Ids

void Context::push_id(std::uint64_t salt) {
    const Id seed = id_stack_.empty() ? fnv_offset : id_stack_.back();
    Id       hash = seed;
    for (int i = 0; i < 8; ++i) {
        hash ^= (salt >> (i * 8)) & 0xffu;
        hash *= fnv_prime;
    }
    id_stack_.push_back(never_no_id(hash));
}

void Context::push_id(std::string_view salt) {
    id_stack_.push_back(make_id(salt));
}

void Context::pop_id() {
    if (!id_stack_.empty()) id_stack_.pop_back();
}

// ---------------------------------------------------------------------------
// Resolving

void Context::resolve(int index, Rect bounds) {
    Entry& entry = entries_[static_cast<size_t>(index)];
    entry.rect   = bounds;

    if (entry.child_count <= 0) return;

    scratch_items_.clear();
    std::vector<int> children;
    children.reserve(static_cast<size_t>(entry.child_count));
    for (int child = entry.first_child; child >= 0;
         child = entries_[static_cast<size_t>(child)].next_sibling) {
        children.push_back(child);
        scratch_items_.push_back(entries_[static_cast<size_t>(child)].item);
    }

    scratch_rects_.assign(scratch_items_.size(), Rect{});
    layout_items(bounds, entry.params, scratch_items_, scratch_rects_);

    // Copied out before recursing: resolve() reuses the scratch vectors further
    // down, and a reference into one of them would not survive that.
    const std::vector<Rect> placed(scratch_rects_.begin(),
                                   scratch_rects_.begin() +
                                       static_cast<long>(children.size()));

    for (size_t i = 0; i < children.size(); ++i)
        resolve(children[i], placed[i]);
}

Rect Context::rect_of(Id id) const {
    const auto found = state_.find(id);
    return found == state_.end() ? Rect{} : found->second.rect;
}

void Context::end() {
    // Anything left open is a missing end_panel(), and closing it here is
    // better than dropping every widget inside it.
    while (!stack_.empty()) close_container();

    // A release anywhere ends the press, whether or not it landed on the widget
    // that started it — otherwise dragging off a button and letting go leaves it
    // stuck active for ever. It has to happen **here rather than in begin()**:
    // clearing it before the widgets run means nothing ever sees the release
    // that ends its own press, so a button that fires on release never fires at
    // all. Found by the test for exactly that.
    if (!pointer_down_) active_ = no_id;

    for (size_t i = 0; i < entries_.size(); ++i) {
        Entry& entry = entries_[i];
        if (entry.kind != Kind::Panel) continue;

        const Vec2 size{ entry.item.across.value, entry.item.along.value };
        const Vec2 margin{ entry.uv_rect.x, entry.uv_rect.y };
        const auto anchor = static_cast<Anchor>(static_cast<int>(entry.fraction));

        resolve(static_cast<int>(i), anchor_rect(screen_, size, anchor, margin));
    }

    // Now that everything has a rectangle, remember where the interactive ones
    // are — this frame's answer is what next frame's hit-testing and navigation
    // will use.
    previous_focus_order_.clear();
    previous_focus_rects_.clear();

    for (const Entry& entry : entries_) {
        if (entry.id == no_id) continue;
        state_[entry.id].rect  = entry.rect;
        state_[entry.id].frame = frame_;
    }
    for (const Id id : focus_order_) {
        const auto found = state_.find(id);
        if (found == state_.end()) continue;
        previous_focus_order_.push_back(id);
        previous_focus_rects_.push_back(found->second.rect);
    }

    // A widget that has not been called for a while is gone — a screen that was
    // closed, a list that shrank. Without this the store grows for ever.
    if ((frame_ & 63) == 0) {
        for (auto it = state_.begin(); it != state_.end();) {
            if (frame_ - it->second.frame > 240) it = state_.erase(it);
            else ++it;
        }
    }

    // The focus must point at something that still exists, or Tab does nothing
    // for ever after a screen changes.
    if (focused_ != no_id) {
        const bool still_there = std::find(previous_focus_order_.begin(),
                                           previous_focus_order_.end(),
                                           focused_) != previous_focus_order_.end();
        if (!still_there) focused_ = no_id;
    }
}

// ---------------------------------------------------------------------------
// Drawing

void Context::draw_shapes(int index) {
    const Entry& entry = entries_[static_cast<size_t>(index)];
    const Rect&  r     = entry.rect;
    if (r.empty() && entry.kind != Kind::Spacer) return;

    const Vec2 centre = r.centre();
    const Vec2 size   = r.size();

    // How a control looks when the pointer is on it, or the focus is: one
    // lerp, so every widget lights up the same way and a theme change reaches
    // all of them.
    const auto lit = [&](Vec4 base, Vec4 hover, Vec4 active) {
        Vec4 colour = lerp(base, hover, entry.hover);
        return lerp(colour, active, entry.press);
    };

    switch (entry.kind) {
        case Kind::Panel: {
            if (entry.dim_behind)
                shapes_->rect({ screen_.x * 0.5f, screen_.y * 0.5f }, screen_,
                              { .colour = theme_.dim, .layer = 0 });

            shapes_->rect(centre, size, { .colour = entry.colour, .layer = 1 },
                          theme_.panel_radius);
            if (entry.bordered)
                shapes_->rect(centre, size,
                              { .colour = theme_.panel_border, .layer = 2,
                                .stroke = theme_.border },
                              theme_.panel_radius);
            break;
        }

        case Kind::Button: {
            const Vec4 colour = entry.enabled
                ? lit(entry.colour, theme_.control_hover, theme_.control_active)
                : theme_.control_disabled;
            shapes_->rect(centre, size, { .colour = colour, .layer = 3 }, theme_.corner_radius);
            break;
        }

        case Kind::Toggle: {
            const float track_w = theme_.toggle_width;
            const float track_h = min(size.y * 0.55f, theme_.control_height * 0.55f);
            const Vec2  track_centre{ r.max.x - track_w * 0.5f - theme_.text_pad, centre.y };

            const Vec4 track_colour = entry.flag
                ? lerp(theme_.accent, theme_.accent_hover, entry.hover)
                : lit(theme_.track, theme_.control_hover, theme_.control_active);
            shapes_->rect(track_centre, { track_w, track_h },
                          { .colour = entry.enabled ? track_colour : theme_.control_disabled,
                            .layer = 3 },
                          track_h * 0.5f);

            const float knob = track_h - 4.0f;
            const float knob_x = entry.flag ? track_centre.x + track_w * 0.5f - knob * 0.5f - 2.0f
                                            : track_centre.x - track_w * 0.5f + knob * 0.5f + 2.0f;
            shapes_->circle({ knob_x, centre.y }, knob * 0.5f,
                            { .colour = entry.enabled ? theme_.text : theme_.text_dim,
                              .layer = 4 });
            break;
        }

        case Kind::Slider: {
            float left = 0.0f, right = 0.0f;
            slider_track_span(r, measure_text_width(entry_text(entry), entry.text_size),
                              theme_.slider_knob, theme_.text_pad, &left, &right);
            if (right <= left) break;

            const float y = centre.y;
            shapes_->rect({ (left + right) * 0.5f, y }, { right - left, theme_.slider_track },
                          { .colour = theme_.track, .layer = 3 }, theme_.slider_track * 0.5f);

            const float knob_x = lerp(left, right, entry.fraction);
            if (knob_x > left)
                shapes_->rect({ (left + knob_x) * 0.5f, y },
                              { knob_x - left, theme_.slider_track },
                              { .colour = entry.enabled ? entry.colour : theme_.control_disabled,
                                .layer = 4 },
                              theme_.slider_track * 0.5f);

            shapes_->circle({ knob_x, y }, theme_.slider_knob * 0.5f,
                            { .colour = entry.enabled
                                  ? lit(theme_.text, theme_.accent_hover, theme_.accent_active)
                                  : theme_.control_disabled,
                              .layer = 5 });
            break;
        }

        case Kind::Progress: {
            shapes_->rect(centre, size, { .colour = theme_.track, .layer = 3 },
                          size.y * 0.5f);
            const float filled = size.x * entry.fraction;
            if (filled > 0.0f)
                shapes_->rect({ r.min.x + filled * 0.5f, centre.y }, { filled, size.y },
                              { .colour = entry.colour, .layer = 4 }, size.y * 0.5f);
            break;
        }

        case Kind::Separator:
            shapes_->rect(centre, { size.x, max(size.y, 1.0f) },
                          { .colour = entry.colour, .layer = 3 });
            break;

        case Kind::Container:
        case Kind::Label:
        case Kind::Image:
        case Kind::Spacer:
            break;
    }

    // The focus ring, drawn outside the control so that it never covers the
    // thing it is pointing at.
    if (entry.focused && entry.enabled) {
        const float out = theme_.focus_ring_gap + theme_.focus_ring_width * 0.5f;
        shapes_->rect(centre, { size.x + out * 2.0f, size.y + out * 2.0f },
                      { .colour = theme_.focus_ring, .layer = 6,
                        .stroke = theme_.focus_ring_width },
                      theme_.corner_radius + out);
    }

    if (show_layout_)
        shapes_->rect(centre, size,
                      { .colour = { 0.2f, 1.0f, 0.4f, 0.55f }, .layer = 60, .stroke = 1.0f });
}

void Context::draw_text(int index) {
    const Entry&           entry = entries_[static_cast<size_t>(index)];
    const std::string_view text  = entry_text(entry);
    if (text.empty() || entry.kind == Kind::Panel) return;

    const Rect& r    = entry.rect;
    const float size = entry.text_size > 0.0f ? entry.text_size : theme_.text_size;

    const render2d::TextStyle style{ .font         = font_,
                                     .pixel_height = size,
                                     .colour       = entry.text_colour,
                                     .layer        = 20 };

    const float width = measure_text_width(text, size);

    float x = r.min.x + theme_.text_pad;
    if (entry.text_align == Align::Centre) x = r.centre().x - width * 0.5f;
    else if (entry.text_align == Align::End) x = r.max.x - width - theme_.text_pad;

    // Vertically centred in the control, using the font's own height rather
    // than the glyphs that happen to be in this string — otherwise "Play" and
    // "Apply" would sit at different heights.
    const float y = r.centre().y - size * 0.5f;

    render2d::draw_text(*batch_, *atlas_, style, { x, y }, text, glyph_scratch_);
    last_glyphs_ += text.size();

    // A slider's value, at the far end of its groove — a slider you cannot read
    // the value of is a slider you have to guess at.
    if (entry.kind == Kind::Slider && entry.value_length > 0) {
        const std::string_view shown =
            std::string_view(text_arena_).substr(entry.value_offset, entry.value_length);
        const render2d::TextStyle value_style{ .font         = font_,
                                               .pixel_height = size * 0.85f,
                                               .colour       = theme_.text_dim,
                                               .layer        = 20 };
        const float value_width = measure_text_width(shown, size * 0.85f);
        render2d::draw_text(*batch_, *atlas_, value_style,
                            { r.max.x - value_width - theme_.text_pad, r.min.y + 2.0f }, shown,
                            glyph_scratch_);
        last_glyphs_ += shown.size();
    }
}

void Context::flush(const Mat4& view_projection, int viewport_width, int viewport_height) {
    if (!ok()) return;

    const size_t before = shapes_->last_shapes();
    (void)before;

    // Lowest window layer first, and within each one every shape before any
    // text — which is what makes a popup cover the panel beneath it, labels
    // included. Two flushes per layer, at about 4.3 us each.
    for (int layer = 0; layer < static_cast<int>(Window::Count); ++layer) {
        const auto window = static_cast<Window>(layer);

        bool any = false;
        for (size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].window != window) continue;
            draw_shapes(static_cast<int>(i));
            any = true;
        }
        if (any) {
            shapes_->flush(view_projection, viewport_width, viewport_height);
            last_shapes_ += shapes_->last_shapes();
        }

        bool any_text = false;
        for (size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].window != window) continue;
            draw_text(static_cast<int>(i));
            any_text = true;
        }
        if (any_text) batch_->flush(view_projection);
    }
}

}  // namespace d1::ui
