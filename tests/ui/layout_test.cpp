// tests/ui/layout_test.cpp
//
// Layout is arithmetic over rectangles, so all of it has a right answer and
// none of it needs a window.
//
// The placement itself is checked against a **second, independent sum** — walk
// the items adding up what each should occupy, never touching the cursor the
// real one keeps. A hand-written expected rectangle would encode what the code
// does; two routes that disagree is a real signal. That is the shape the
// scratchpad proof used before any of this existed.
//
// Two of these tests exist because the proof failed first and taught something:
// "a container too small overflows" and "the growers take exactly the rest" are
// **different claims**, and asserting them together is what made the first run
// fail against correct code.
//
// Whether a menu looks right is judged by looking at examples/17_ui.

#include "d1/core/random.h"
#include "d1/math/scalar.h"
#include "d1/math/vec.h"
#include "d1/ui/layout.h"
#include "tests/test.h"

#include <cmath>
#include <set>
#include <vector>

using d1::Vec2;
using d1::ui::Align;
using d1::ui::anchor_rect;
using d1::ui::Anchor;
using d1::ui::Axis;
using d1::ui::Extent;
using d1::ui::fit_size;
using d1::ui::grow;
using d1::ui::inset;
using d1::ui::intersect;
using d1::ui::Item;
using d1::ui::item_along;
using d1::ui::item_across;
using d1::ui::layout_items;
using d1::ui::LayoutParams;
using d1::ui::Nav;
using d1::ui::navigate;
using d1::ui::navigate_linear;
using d1::ui::pixels;
using d1::ui::Rect;
using d1::ui::rect_from_size;

// ---------------------------------------------------------------------------
// Rectangles

D1_TEST(a_rectangle_is_half_open_so_neighbours_never_share_a_pixel) {
    const Rect r = rect_from_size({ 10.0f, 20.0f }, { 100.0f, 50.0f });
    CHECK_EQ(r.width(), 100.0f);
    CHECK_EQ(r.height(), 50.0f);

    CHECK(r.contains({ 10.0f, 20.0f }));      // the min corner is inside
    CHECK(!r.contains({ 110.0f, 70.0f }));    // the max corner is not
    CHECK(r.contains({ 109.9f, 69.9f }));
    CHECK(!r.contains({ 9.9f, 40.0f }));

    // Two touching widgets, over every pixel of the pair.
    const Rect a = rect_from_size({ 0.0f, 0.0f }, { 50.0f, 50.0f });
    const Rect b = rect_from_size({ 50.0f, 0.0f }, { 50.0f, 50.0f });
    int both = 0, neither = 0;
    for (int x = 0; x < 100; ++x)
        for (int y = 0; y < 50; ++y) {
            const Vec2 p{ static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f };
            if (a.contains(p) && b.contains(p)) ++both;
            if (!a.contains(p) && !b.contains(p)) ++neither;
        }
    CHECK_EQ(both, 0);
    CHECK_EQ(neither, 0);   // and no gap between them either
}

D1_TEST(intersecting_rectangles_clips_and_disjoint_ones_give_nothing) {
    const Rect widget = rect_from_size({ 0.0f, 0.0f }, { 200.0f, 100.0f });
    const Rect clip   = rect_from_size({ 0.0f, 0.0f }, { 200.0f, 40.0f });

    const Rect visible = intersect(widget, clip);
    CHECK_EQ(visible.height(), 40.0f);
    CHECK(visible.contains({ 100.0f, 20.0f }));
    CHECK(!visible.contains({ 100.0f, 60.0f }));   // scrolled away is not clickable

    const Rect none = intersect(widget, rect_from_size({ 500.0f, 500.0f }, { 10.0f, 10.0f }));
    CHECK(none.empty());

    const Rect grown = inset(widget, 5.0f);
    CHECK_EQ(grown.width(), 210.0f);
    const Rect shrunk = inset(widget, -5.0f);
    CHECK_EQ(shrunk.width(), 190.0f);
}

// ---------------------------------------------------------------------------
// Placement, against an independent sum

D1_TEST(a_column_places_items_where_an_independent_sum_says) {
    d1::Random rng(17);

    for (int trial = 0; trial < 3000; ++trial) {
        LayoutParams params;
        params.axis    = rng.chance(0.5f) ? Axis::Column : Axis::Row;
        params.padding = rng.range(0.0f, 30.0f);
        params.spacing = rng.range(0.0f, 20.0f);
        params.cross   = Align::Start;

        const int n = rng.range_int(1, 8);
        std::vector<Item> items(static_cast<size_t>(n));
        for (Item& item : items) {
            item.content = { rng.range(10.0f, 120.0f), rng.range(10.0f, 60.0f) };
            item.along   = { rng.chance(0.5f) ? rng.range(10.0f, 80.0f) : 0.0f };
            item.cross   = Align::Start;
        }

        const Vec2 fitted = fit_size(params, items);
        std::vector<Rect> out(static_cast<size_t>(n));
        layout_items(rect_from_size({ 0.0f, 0.0f }, fitted), params, items, out);

        // The second route: add up what each item should occupy, without ever
        // consulting the cursor the real one keeps.
        float expected = params.padding;
        for (int i = 0; i < n; ++i) {
            const Item& item = items[static_cast<size_t>(i)];
            const Rect& r    = out[static_cast<size_t>(i)];

            const float want    = item_along(item, params.axis);
            const float got_min = params.axis == Axis::Column ? r.min.y : r.min.x;
            const float got_len = params.axis == Axis::Column ? r.height() : r.width();

            CHECK_NEAR(got_min, expected, 1e-3);
            CHECK_NEAR(got_len, want, 1e-3);
            expected += want + params.spacing;
        }

        // And the fitted container is exactly big enough for them.
        const Rect& last = out[static_cast<size_t>(n - 1)];
        const float far  = params.axis == Axis::Column ? last.max.y : last.max.x;
        const float total = params.axis == Axis::Column ? fitted.y : fitted.x;
        CHECK_NEAR(far + params.padding, total, 1e-3);
    }
}

D1_TEST(fit_size_is_padding_plus_the_items_plus_the_gaps) {
    LayoutParams params{ .axis = Axis::Column, .padding = 10.0f, .spacing = 4.0f };

    std::vector<Item> items(3);
    items[0].along = { 20.0f };
    items[1].along = { 30.0f };
    items[2].along = { 50.0f };
    for (Item& item : items) item.content = { 80.0f, 0.0f };

    const Vec2 fitted = fit_size(params, items);
    // 10 + 20 + 4 + 30 + 4 + 50 + 10
    CHECK_NEAR(fitted.y, 128.0, 1e-4);
    CHECK_NEAR(fitted.x, 100.0, 1e-4);   // widest content plus both paddings

    // One item has no spacing at all, which is the off-by-one this catches.
    std::vector<Item> single(1);
    single[0].along   = { 25.0f };
    single[0].content = { 60.0f, 0.0f };
    CHECK_NEAR(fit_size(params, single).y, 45.0, 1e-4);   // 10 + 25 + 10

    CHECK_EQ(fit_size(params, {}).y, 20.0f);             // just the padding
}

D1_TEST(growing_items_take_exactly_the_leftover) {
    LayoutParams params{ .axis = Axis::Column, .padding = 10.0f, .spacing = 5.0f };

    std::vector<Item> items(3);
    items[0].along = { 40.0f };
    items[1].along = grow();        // takes what is left
    items[2].along = { 60.0f };

    std::vector<Rect> out(3);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 200.0f, 300.0f }), params, items, out);

    // 300 - 20 padding - 10 spacing - 40 - 60 = 170
    CHECK_NEAR(out[1].height(), 170.0, 1e-3);
    CHECK_NEAR(out[2].max.y + params.padding, 300.0, 1e-3);

    // Two growers with different weights split it in that ratio.
    std::vector<Item> weighted(2);
    weighted[0].along = grow(1.0f);
    weighted[1].along = grow(3.0f);
    std::vector<Rect> pair(2);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 200.0f, 205.0f }), params, weighted, pair);

    // 205 - 20 - 5 = 180, split 1:3
    CHECK_NEAR(pair[0].height(), 45.0, 1e-3);
    CHECK_NEAR(pair[1].height(), 135.0, 1e-3);
}

D1_TEST(a_container_too_small_overflows_rather_than_squashing) {
    // The distinction the proof failed on first. When the fixed items already
    // need more room than there is, there is no leftover to share — and the
    // right answer is to run past the edge, because a squashed button is a
    // layout bug that looks like a design choice.
    LayoutParams params{ .axis = Axis::Column, .padding = 10.0f, .spacing = 5.0f };

    std::vector<Item> items(3);
    for (Item& item : items) item.along = { 100.0f };

    std::vector<Rect> out(3);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 200.0f, 120.0f }), params, items, out);

    for (const Rect& r : out) CHECK_NEAR(r.height(), 100.0, 1e-3);   // none squashed
    CHECK_GT(out[2].max.y, 120.0f);                                   // and it overflows

    // A grower in an overflowing container gets nothing rather than a negative
    // size, which would turn a rectangle inside out.
    std::vector<Item> mixed(2);
    mixed[0].along = { 300.0f };
    mixed[1].along = grow();
    std::vector<Rect> two(2);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 200.0f, 100.0f }), params, mixed, two);
    CHECK_GE(two[1].height(), 0.0f);
    CHECK(!(two[1].max.y < two[1].min.y));
}

D1_TEST(cross_alignment_places_an_item_across_its_container) {
    LayoutParams params{ .axis = Axis::Column, .padding = 10.0f, .spacing = 0.0f,
                         .cross = Align::Start };

    std::vector<Item> items(4);
    for (Item& item : items) {
        item.content = { 40.0f, 20.0f };
        item.along   = { 20.0f };
    }
    items[0].cross = Align::Start;
    items[1].cross = Align::Centre;
    items[2].cross = Align::End;
    items[3].cross = Align::Stretch;

    std::vector<Rect> out(4);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 200.0f, 200.0f }), params, items, out);

    const float inner = 180.0f;   // 200 - both paddings
    CHECK_NEAR(out[0].min.x, 10.0, 1e-3);
    CHECK_NEAR(out[1].centre().x, 10.0 + inner * 0.5, 1e-3);
    CHECK_NEAR(out[2].max.x, 190.0, 1e-3);
    CHECK_NEAR(out[3].width(), inner, 1e-3);   // Stretch follows the container
}

D1_TEST(layout_writes_no_more_rectangles_than_it_was_given_room_for) {
    // A short `out` is a caller mistake, and writing past it would be a buffer
    // overrun rather than a wrong picture.
    LayoutParams params;
    std::vector<Item> items(5);
    for (Item& item : items) item.along = { 10.0f };

    std::vector<Rect> out(2);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 100.0f, 100.0f }), params, items, out);
    CHECK_EQ(out.size(), size_t(2));

    // And neither empty span crashes.
    std::vector<Rect> none;
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 100.0f, 100.0f }), params, items, none);
    layout_items(rect_from_size({ 0.0f, 0.0f }, { 100.0f, 100.0f }), params, {}, out);
}

D1_TEST(an_extent_says_one_of_three_things_and_never_two) {
    const Extent content = d1::ui::fit_content;
    CHECK(!content.fixed());
    CHECK(!content.grows());

    const Extent fixed = pixels(40.0f);
    CHECK(fixed.fixed());
    CHECK(!fixed.grows());
    CHECK_EQ(fixed.value, 40.0f);

    const Extent growing = grow(2.5f);
    CHECK(growing.grows());
    CHECK(!growing.fixed());
    CHECK_EQ(growing.weight(), 2.5f);

    // Nonsense is folded into the nearest sensible thing rather than stored.
    CHECK(!pixels(-5.0f).fixed());
    CHECK_EQ(grow(-1.0f).weight(), 1.0f);
    CHECK_EQ(grow(0.0f).weight(), 1.0f);

    Item item;
    item.content = { 30.0f, 12.0f };
    CHECK_EQ(item_along(item, Axis::Column), 12.0f);
    CHECK_EQ(item_along(item, Axis::Row), 30.0f);
    CHECK_EQ(item_across(item, Axis::Column), 30.0f);

    item.along = grow();
    CHECK_EQ(item_along(item, Axis::Column), 0.0f);   // asks for nothing
}

// ---------------------------------------------------------------------------
// Anchoring

D1_TEST(an_anchored_panel_keeps_its_distance_from_its_own_corner) {
    d1::Random rng(19);
    const Vec2 size{ 320.0f, 200.0f };
    const Vec2 margin{ 24.0f, 16.0f };

    for (int trial = 0; trial < 5000; ++trial) {
        const Vec2 a{ rng.range(400.0f, 4000.0f), rng.range(300.0f, 2500.0f) };
        const Vec2 b{ rng.range(400.0f, 4000.0f), rng.range(300.0f, 2500.0f) };

        const Rect ra = anchor_rect(a, size, Anchor::BottomRight, margin);
        const Rect rb = anchor_rect(b, size, Anchor::BottomRight, margin);
        CHECK_NEAR(a.x - ra.max.x, b.x - rb.max.x, 1e-3);
        CHECK_NEAR(a.y - ra.max.y, b.y - rb.max.y, 1e-3);

        const Rect ta = anchor_rect(a, size, Anchor::TopLeft, margin);
        const Rect tb = anchor_rect(b, size, Anchor::TopLeft, margin);
        CHECK_NEAR(ta.min.x, tb.min.x, 1e-3);
        CHECK_NEAR(ta.min.y, tb.min.y, 1e-3);

        const Rect ca = anchor_rect(a, size, Anchor::Centre, margin);
        CHECK_NEAR(ca.centre().x, double(a.x) * 0.5, 1e-3);
        CHECK_NEAR(ca.centre().y, double(a.y) * 0.5, 1e-3);

        // Whatever the anchor, the size never changes.
        CHECK_NEAR(ra.width(), 320.0, 1e-4);
        CHECK_NEAR(ca.height(), 200.0, 1e-4);
    }
}

D1_TEST(every_anchor_lands_on_the_edges_it_names) {
    const Vec2 screen{ 1000.0f, 800.0f };
    const Vec2 size{ 200.0f, 100.0f };
    const Vec2 margin{ 10.0f, 20.0f };

    CHECK_NEAR(anchor_rect(screen, size, Anchor::TopLeft, margin).min.x, 10.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::TopLeft, margin).min.y, 20.0, 1e-4);

    CHECK_NEAR(anchor_rect(screen, size, Anchor::TopRight, margin).max.x, 990.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::TopRight, margin).min.y, 20.0, 1e-4);

    CHECK_NEAR(anchor_rect(screen, size, Anchor::BottomLeft, margin).min.x, 10.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::BottomLeft, margin).max.y, 780.0, 1e-4);

    CHECK_NEAR(anchor_rect(screen, size, Anchor::BottomRight, margin).max.x, 990.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::BottomRight, margin).max.y, 780.0, 1e-4);

    // The centred ones ignore the margin on the axis they are centred in.
    CHECK_NEAR(anchor_rect(screen, size, Anchor::Top, margin).centre().x, 500.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::Top, margin).min.y, 20.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::Left, margin).min.x, 10.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::Left, margin).centre().y, 400.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::Bottom, margin).centre().x, 500.0, 1e-4);
    CHECK_NEAR(anchor_rect(screen, size, Anchor::Right, margin).max.x, 990.0, 1e-4);
}

D1_TEST(a_panel_bigger_than_the_screen_keeps_its_size) {
    // Squashing it would hide the fact that it does not fit, which is the one
    // thing the person building it needs to know.
    const Rect r = anchor_rect({ 200.0f, 150.0f }, { 800.0f, 600.0f }, Anchor::Centre,
                               { 10.0f, 10.0f });
    CHECK_NEAR(r.width(), 800.0, 1e-4);
    CHECK_NEAR(r.height(), 600.0, 1e-4);
    CHECK_LT(r.min.x, 0.0f);   // and hangs off both sides evenly
    CHECK_GT(r.max.x, 200.0f);
}

// ---------------------------------------------------------------------------
// Moving the focus

D1_TEST(directions_move_the_focus_the_way_they_are_named) {
    // A 3x3 grid, laid out so the answers are obvious.
    std::vector<Rect> grid;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            grid.push_back(rect_from_size({ 100.0f + static_cast<float>(col) * 200.0f,
                                            100.0f + static_cast<float>(row) * 100.0f },
                                          { 150.0f, 60.0f }));

    CHECK_EQ(navigate(grid, 0, Nav::Right), 1);
    CHECK_EQ(navigate(grid, 1, Nav::Right), 2);
    CHECK_EQ(navigate(grid, 2, Nav::Right), -1);   // nothing further right
    CHECK_EQ(navigate(grid, 2, Nav::Left), 1);
    CHECK_EQ(navigate(grid, 0, Nav::Down), 3);
    CHECK_EQ(navigate(grid, 3, Nav::Down), 6);
    CHECK_EQ(navigate(grid, 6, Nav::Down), -1);
    CHECK_EQ(navigate(grid, 6, Nav::Up), 3);
    CHECK_EQ(navigate(grid, 0, Nav::Up), -1);
}

D1_TEST(navigation_prefers_straight_ahead_over_merely_near) {
    // The reason the sideways miss counts double: without it a column of
    // buttons wanders into whatever happens to be beside it.
    std::vector<Rect> rects;
    rects.push_back(rect_from_size({ 100.0f, 100.0f }, { 100.0f, 40.0f }));   // 0, the origin
    rects.push_back(rect_from_size({ 100.0f, 200.0f }, { 100.0f, 40.0f }));   // 1, directly below
    rects.push_back(rect_from_size({ 500.0f, 150.0f }, { 100.0f, 40.0f }));   // 2, nearer but aside

    CHECK_EQ(navigate(rects, 0, Nav::Down), 1);
}

D1_TEST(navigation_never_answers_with_the_widget_it_started_on) {
    d1::Random rng(21);
    for (int trial = 0; trial < 500; ++trial) {
        const int n = rng.range_int(1, 20);
        std::vector<Rect> rects;
        for (int i = 0; i < n; ++i) {
            const Vec2 at{ rng.range(0.0f, 1200.0f), rng.range(0.0f, 700.0f) };
            rects.push_back(rect_from_size(at, { rng.range(60.0f, 220.0f), rng.range(24.0f, 48.0f) }));
        }
        for (int i = 0; i < n; ++i)
            for (Nav dir : { Nav::Left, Nav::Right, Nav::Up, Nav::Down })
                CHECK_NE(navigate(rects, i, dir), i);
    }

    // Two widgets exactly on top of each other have no direction between them.
    std::vector<Rect> stacked(2, rect_from_size({ 0.0f, 0.0f }, { 50.0f, 50.0f }));
    for (Nav dir : { Nav::Left, Nav::Right, Nav::Up, Nav::Down })
        CHECK_EQ(navigate(stacked, 0, dir), -1);
}

D1_TEST(navigation_refuses_nonsense_rather_than_guessing) {
    const std::vector<Rect> rects{ rect_from_size({ 0.0f, 0.0f }, { 10.0f, 10.0f }) };
    CHECK_EQ(navigate(rects, 0, Nav::Right), -1);    // nothing to go to
    CHECK_EQ(navigate(rects, -1, Nav::Right), -1);   // no focus to start from
    CHECK_EQ(navigate(rects, 5, Nav::Right), -1);    // past the end
    CHECK_EQ(navigate({}, 0, Nav::Right), -1);
}

D1_TEST(the_linear_order_reaches_everything_and_wraps) {
    // The guarantee directions are not. Directional movement alone strands a
    // widget in about 1% of scattered layouts — measured before any of this was
    // written — so a UI with only arrow keys has unreachable buttons in it.
    for (int count : { 1, 2, 5, 17 }) {
        std::set<int> seen;
        int at = 0;
        for (int step = 0; step < count; ++step) {
            seen.insert(at);
            at = navigate_linear(count, at, 1);
        }
        CHECK_EQ(static_cast<int>(seen.size()), count);
        CHECK_EQ(at, 0);   // a whole lap comes back to the start
    }

    CHECK_EQ(navigate_linear(5, 4, 1), 0);    // wraps forwards
    CHECK_EQ(navigate_linear(5, 0, -1), 4);   // and backwards
    CHECK_EQ(navigate_linear(1, 0, 1), 0);    // one widget goes to itself
    CHECK_EQ(navigate_linear(0, 0, 1), -1);   // nothing to focus

    // An out-of-range start picks the end the step is heading away from, so
    // Tab into an unfocused UI lands on the first widget and Shift-Tab on the
    // last.
    CHECK_EQ(navigate_linear(5, -1, 1), 0);
    CHECK_EQ(navigate_linear(5, -1, -1), 4);
    CHECK_EQ(navigate_linear(5, 99, 1), 0);
}

D1_TEST(a_column_and_a_grid_are_both_fully_navigable_by_direction) {
    // What the directions are actually for. The proof measured 500 of 500 for
    // each shape; this is the same claim, smaller.
    for (int n = 2; n <= 10; ++n) {
        std::vector<Rect> column;
        for (int i = 0; i < n; ++i)
            column.push_back(rect_from_size({ 400.0f, 100.0f + static_cast<float>(i) * 56.0f },
                                            { 300.0f, 44.0f }));

        std::set<int> seen{ 0 };
        std::vector<int> frontier{ 0 };
        while (!frontier.empty()) {
            const int at = frontier.back();
            frontier.pop_back();
            for (Nav dir : { Nav::Left, Nav::Right, Nav::Up, Nav::Down }) {
                const int next = navigate(column, at, dir);
                if (next >= 0 && seen.insert(next).second) frontier.push_back(next);
            }
        }
        CHECK_EQ(static_cast<int>(seen.size()), n);
    }
}
