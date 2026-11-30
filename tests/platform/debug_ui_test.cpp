// tests/platform/debug_ui_test.cpp
//
// Almost all of DebugUI needs a window, an OpenGL context and an ImGui context,
// and is judged by looking at it. The visibility flag is the exception — it is
// plain data, so the default and the toggle are pinned down here.
//
// **What is deliberately not tested here: that a hidden panel stops capturing
// the mouse.** There was a test for it. It passed, and mutation testing showed
// it could not fail: `wants_mouse()` reads `created_ && visible_ && ...`, and
// with no window `created_` is false, so the answer is already false before
// `visible_` is ever looked at. Deleting the visibility check from the engine
// left every assertion green. A test that cannot fail is worse than no test,
// because it is believed.
//
// Testing it properly would need a real window and GL context, or an invented
// seam that exists only to be tested. Neither is worth it for one `&&`. It is
// verified in examples/08_debug instead, which says out loud where each click
// went: press F1 to hide the panel, click where the panel used to be, and the
// log must say the click reached the world.

#include "d1/platform/debug_ui.h"
#include "tests/test.h"

D1_TEST(debug_ui_starts_visible) {
    // A UI that was deliberately created and then shows nothing is the more
    // surprising default. A program that wants to open clean says so, the way
    // examples/08_debug does.
    d1::DebugUI ui;
    CHECK(ui.visible());
    CHECK(!ui.ok());   // and none of this needed a window
}

D1_TEST(debug_ui_visibility_toggles) {
    d1::DebugUI ui;

    ui.toggle_visible();
    CHECK(!ui.visible());
    ui.toggle_visible();
    CHECK(ui.visible());

    // set_visible is not a toggle: setting it to what it already is leaves it
    // there. Worth saying, because writing toggle_visible() in terms of
    // set_visible(true) is an easy and silent mistake.
    ui.set_visible(false);
    CHECK(!ui.visible());
    ui.set_visible(false);
    CHECK(!ui.visible());
    ui.set_visible(true);
    CHECK(ui.visible());
}
