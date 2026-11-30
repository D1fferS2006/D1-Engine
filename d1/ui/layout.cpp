#include "d1/ui/layout.h"

#include <cmath>

namespace d1::ui {

Rect rect_from_size(Vec2 at, Vec2 size) {
    return { at, { at.x + size.x, at.y + size.y } };
}

Rect intersect(Rect a, Rect b) {
    return { { max(a.min.x, b.min.x), max(a.min.y, b.min.y) },
             { min(a.max.x, b.max.x), min(a.max.y, b.max.y) } };
}

Rect inset(Rect r, float amount) {
    return { { r.min.x - amount, r.min.y - amount }, { r.max.x + amount, r.max.y + amount } };
}

float item_along(const Item& item, Axis axis) {
    const float content = axis == Axis::Column ? item.content.y : item.content.x;
    if (item.along.fixed()) return item.along.value;
    if (item.along.grows()) return 0.0f;   // takes the leftover instead of asking
    return content;
}

float item_across(const Item& item, Axis axis) {
    const float content = axis == Axis::Column ? item.content.x : item.content.y;
    return item.across.fixed() ? item.across.value : content;
}

Vec2 fit_size(const LayoutParams& params, std::span<const Item> items) {
    float along = 0.0f;
    float across = 0.0f;

    for (const Item& item : items) {
        along += item_along(item, params.axis);
        across = max(across, item_across(item, params.axis));
    }
    if (items.size() > 1) along += params.spacing * static_cast<float>(items.size() - 1);

    along  += params.padding * 2.0f;
    across += params.padding * 2.0f;

    return params.axis == Axis::Column ? Vec2{ across, along } : Vec2{ along, across };
}

void layout_items(Rect bounds, const LayoutParams& params, std::span<const Item> items,
                  std::span<Rect> out) {
    if (items.empty() || out.empty()) return;

    const bool  column = params.axis == Axis::Column;
    const float inner_along =
        (column ? bounds.height() : bounds.width()) - params.padding * 2.0f;
    const float inner_across =
        (column ? bounds.width() : bounds.height()) - params.padding * 2.0f;

    // What the fixed and content-sized items need, and therefore what is left
    // for the growing ones. Clamped at zero: when the fixed items already need
    // more than there is, the content overflows rather than being squashed.
    float used = params.spacing * static_cast<float>(items.size() - 1);
    float total_weight = 0.0f;
    for (const Item& item : items) {
        used += item_along(item, params.axis);
        total_weight += item.along.weight();
    }
    const float leftover = max(inner_along - used, 0.0f);

    const size_t count = items.size() < out.size() ? items.size() : out.size();
    float        cursor = params.padding;

    for (size_t i = 0; i < count; ++i) {
        const Item& item = items[i];

        float along = item_along(item, params.axis);
        if (item.along.grows() && total_weight > 0.0f)
            along = leftover * (item.along.weight() / total_weight);

        // An item's own alignment wins; Inherit is how it declines to have one.
        // If the container also says Inherit, nothing is aligned and Start is
        // the only answer left that is not a guess.
        Align align = item.cross == Align::Inherit ? params.cross : item.cross;
        if (align == Align::Inherit) align = Align::Start;

        // A size the item asked for in so many pixels wins over the alignment:
        // Stretch is what a container does to items with no opinion, not an
        // override of the ones that have one. Without this a button in a row
        // is as tall as the row rather than as tall as a button.
        float across = item_across(item, params.axis);
        if (!item.across.fixed() && (item.across.grows() || align == Align::Stretch))
            across = inner_across;
        across = min(across, inner_across);

        float cross_offset = params.padding;
        if (align == Align::Centre) cross_offset += (inner_across - across) * 0.5f;
        else if (align == Align::End) cross_offset += inner_across - across;

        const Vec2 at = column ? Vec2{ bounds.min.x + cross_offset, bounds.min.y + cursor }
                               : Vec2{ bounds.min.x + cursor, bounds.min.y + cross_offset };
        const Vec2 size = column ? Vec2{ across, along } : Vec2{ along, across };

        out[i] = rect_from_size(at, size);
        cursor += along + params.spacing;
    }
}

Rect anchor_rect(Vec2 screen, Vec2 size, Anchor anchor, Vec2 margin) {
    float x = 0.0f;
    float y = 0.0f;

    switch (anchor) {
        case Anchor::TopLeft:
        case Anchor::Left:
        case Anchor::BottomLeft:
            x = margin.x;
            break;
        case Anchor::Top:
        case Anchor::Centre:
        case Anchor::Bottom:
            // Centred, so the margin is not measured from anything.
            x = (screen.x - size.x) * 0.5f;
            break;
        case Anchor::TopRight:
        case Anchor::Right:
        case Anchor::BottomRight:
            x = screen.x - size.x - margin.x;
            break;
    }

    switch (anchor) {
        case Anchor::TopLeft:
        case Anchor::Top:
        case Anchor::TopRight:
            y = margin.y;
            break;
        case Anchor::Left:
        case Anchor::Centre:
        case Anchor::Right:
            y = (screen.y - size.y) * 0.5f;
            break;
        case Anchor::BottomLeft:
        case Anchor::Bottom:
        case Anchor::BottomRight:
            y = screen.y - size.y - margin.y;
            break;
    }

    return rect_from_size({ x, y }, size);
}

int navigate(std::span<const Rect> rects, int from, Nav dir) {
    if (from < 0 || from >= static_cast<int>(rects.size())) return -1;

    const Vec2 origin = rects[static_cast<size_t>(from)].centre();

    int   best       = -1;
    float best_score = 0.0f;

    for (size_t i = 0; i < rects.size(); ++i) {
        if (static_cast<int>(i) == from) continue;

        const Vec2  centre = rects[i].centre();
        const float dx     = centre.x - origin.x;
        const float dy     = centre.y - origin.y;

        float forward  = 0.0f;
        float sideways = 0.0f;
        switch (dir) {
            case Nav::Left:  forward = -dx; sideways = std::fabs(dy); break;
            case Nav::Right: forward =  dx; sideways = std::fabs(dy); break;
            case Nav::Up:    forward = -dy; sideways = std::fabs(dx); break;
            case Nav::Down:  forward =  dy; sideways = std::fabs(dx); break;
        }

        // Not that way at all. Also excludes anything sharing this centre,
        // which is what keeps a widget from navigating to itself.
        if (forward <= 0.0f) continue;

        // Sideways counts double, so "directly below" beats "nearer, but off
        // to one side" — which is what makes a column of buttons walk down
        // rather than wander into whatever is beside it.
        const float score = forward + sideways * 2.0f;
        if (best < 0 || score < best_score) {
            best       = static_cast<int>(i);
            best_score = score;
        }
    }
    return best;
}

int navigate_linear(int count, int from, int step) {
    if (count <= 0) return -1;
    if (from < 0 || from >= count) return step >= 0 ? 0 : count - 1;

    // Wraps, which is the whole point: a linear order that can run out is one
    // a focus can fall off the end of.
    return ((from + step) % count + count) % count;
}

}  // namespace d1::ui
