// d1/platform/debug_ui.h
//
// What it does: sets Dear ImGui up on top of our Window and OpenGL context,
// and gets it out of the way again. Three calls a frame — begin(), your
// windows, end() — and one question: did the UI want that click, or did the
// game?
//
// Why it exists, and why it is this thin: ImGui is already the interface. It
// needs no wrapping, and wrapping it would be the mistake — every helper we
// added would be a thing to maintain and a thing between the user and the
// documentation everyone else on the internet is reading. What actually needs
// writing is the part ImGui cannot know about: which window it lives in, where
// its settings file goes, and how its backend gets to see events that Window
// owns. That is all this is.
//
// **It lives in platform/ because it touches SDL.** ImGui's SDL3 backend needs
// the SDL_Window and every SDL_Event, and platform/ is the only place allowed
// to know SDL exists — architectural rule 6. Everything above this calls
// ImGui:: functions directly, and never learns how the events got there.
//
// **Developer tools only.** Stats overlays, tweakable values, live plots,
// inspectors: ImGui. Anything a player sees — menus, HUD, buttons — is ours,
// in d1/ui/, drawn with our renderer. README.md is explicit that if those two
// ever blur, the rule has been broken.
//
//     DebugUI ui;
//     ui.create(window);
//     while (running) {
//         window.poll_events(input);
//         ui.begin();
//         ImGui::Begin("stats");
//         ImGui::Text("%.0f fps", timer.fps());
//         ImGui::End();
//         ... draw the world ...
//         ui.end();            // the UI goes on top, so this is last
//         window.swap();
//     }
//
// **Ask before acting on a click.** While the cursor is over an ImGui window,
// `wants_mouse()` is true and the game should not also fire a weapon or pick an
// object with that click. Same for `wants_keyboard()` while something is being
// typed into a debug console. Forgetting this is why debug UIs get a reputation
// for shooting the player's gun when you drag a slider.
//
// **One switch turns the whole thing off.** `visible()` is the flag every panel
// should be drawn behind, and `toggle_visible()` is what a key binding calls.
// The engine deliberately does not own that key: F1 is what the examples use,
// but a game that wants `~` or F12 should not have to fight us for it. Same
// reasoning as the camera controllers, none of which reads a keyboard either.

#pragma once

namespace d1 {

class Window;

class DebugUI {
public:
    DebugUI() = default;
    ~DebugUI();

    DebugUI(const DebugUI&)            = delete;
    DebugUI& operator=(const DebugUI&) = delete;

    // Creates the ImGui context and installs the SDL3 and OpenGL3 backends,
    // and registers an event hook on the window so the backend sees input.
    //
    // `settings_file` is where ImGui remembers window positions between runs.
    // Left null, **nothing is written at all** — which is the deliberate
    // default, because ImGui otherwise drops an `imgui.ini` into whatever
    // directory the program happened to be launched from. Pass a real path when
    // you want layouts to persist.
    bool create(Window& window, const char* settings_file = nullptr);

    void destroy();

    void begin();
    void end();

    // Whether the UI is using the mouse or keyboard this frame. Check before
    // letting a click or a keypress reach the game.
    //
    // Both are **false whenever the window has the mouse captured**. With the
    // cursor hidden and locked for looking around there is no pointer to click
    // with, so begin() switches ImGui's input off for as long as that lasts —
    // otherwise its invisible cursor wanders over the panel pressing things
    // while you fly.
    //
    // Both are also **false while hidden**. A panel nobody can see must not be
    // the reason a click did not reach the game — that is a bug that looks like
    // the mouse being broken, and it is the whole point of having one switch.
    bool wants_mouse() const;
    bool wants_keyboard() const;

    bool ok() const { return created_; }

    // The one switch. Draw every debug panel behind `visible()`, and bind a key
    // to `toggle_visible()`. Defaults to true: a UI you went to the trouble of
    // creating showing nothing at all would be the more surprising default.
    //
    // These work before create() and after destroy(), so a program can decide
    // how it starts before it has a window — which is also what lets them be
    // tested with no window at all.
    bool visible() const { return visible_; }
    void set_visible(bool visible) { visible_ = visible; }
    void toggle_visible() { visible_ = !visible_; }

private:
    Window* window_  = nullptr;
    bool    created_ = false;
    bool    visible_ = true;
};

// ---------------------------------------------------------------------------
// The always-on overlay.
//
// A few pixels in a corner with the frame rate in them, and nothing else. It is
// what stays on screen when everything else is hidden, so that "the debug UI is
// off" and "the program has frozen" do not look the same.
//
// It is deliberately **not** behind DebugUI::visible(): the point of it is to
// be the thing that survives. It also ignores the mouse entirely — clicks pass
// straight through to the world underneath, so it can sit over the game without
// ever being in the way.

enum class Corner { TopLeft, TopRight, BottomLeft, BottomRight };

void fps_overlay(double fps, double frame_ms, Corner corner = Corner::TopRight);

// ---------------------------------------------------------------------------
// The two windows.
//
// Both keep their own state — whether they are open, what has been typed, how
// the list is sorted — rather than putting it in core/Console and
// core/Profiler, which know nothing about being looked at. That is what lets
// those two be tested with no window, and it means a game can have two consoles
// on one Console if it ever wants them.

class Console;
class Profiler;

// Each has two ways in. `draw()` is the standalone window, titled and closable
// via `open`. `draw_contents()` is the same widgets with no window around them,
// for putting inside something else — a tab, a child region, a panel of your
// own. `draw()` is `Begin` + `draw_contents()` + `End` and nothing more, so the
// two can never drift apart.

struct ConsoleWindow {
    bool open = true;

    // Fixed, because ImGui's text field wants a plain buffer and 256 characters
    // is a long command. Overflowing it truncates rather than corrupting.
    char input[256] = {};

    // Set after anything is printed, so the view follows new output the way a
    // terminal does — but only when already at the bottom, or scrolling back to
    // read something would fight you.
    bool scroll_to_bottom = true;

    void draw(Console& console);
    void draw_contents(Console& console);
};

struct ProfilerWindow {
    bool open = true;

    // Sorted by self time by default, because that is the number that answers
    // "what is slow". Inclusive time sorts every outer scope to the top, which
    // is true and useless.
    bool sort_by_self = true;
    bool show_tree    = true;

    void draw(const Profiler& profiler);
    void draw_contents(const Profiler& profiler);
};

}  // namespace d1
