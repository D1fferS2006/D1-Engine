#include "d1/game/app.h"

#include "d1/core/log.h"
#include "d1/game/scene_stack.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/render_state.h"

#include <glad/gl.h>

#include <string>

namespace d1::game {
namespace {

// Registered on the app's console rather than on each game's, because every
// example wrote this one out by hand and none of them wrote it differently.
void cmd_quit(void* user, int, const char* const*) {
    static_cast<App*>(user)->request_quit();
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    App&       app = *static_cast<App*>(user);
    const bool on =
        argc > 1 ? (std::string(argv[1]) == "on") : !app.debug_ui().visible();
    app.debug_ui().set_visible(on);
    app.console().print(on ? "developer panel on" : "developer panel off");
}

}  // namespace

App::~App() = default;

App::App(const AppDesc& desc)
    : desc_(desc), window_(desc.window), timer_(desc.fixed_dt) {
    if (!window_.ok()) return;   // Window has already logged why

    if (desc_.print_gl_info) gfx::print_gl_info();
    gfx::enable_debug_output();
    if (desc_.reversed_z) gfx::enable_reversed_z();

    if (desc_.debug_ui) {
        if (!debug_ui_.create(window_)) {
            log_error("app: the developer UI could not be created");
            return;
        }
        // Hidden to start, the way every example that had one set it. A panel
        // in front of the first frame is in the way of the thing being looked
        // at.
        debug_ui_.set_visible(false);
    }

    if (desc_.console) {
        register_commands();
        // Mirrors console output to the log, which is what makes an example
        // drivable from a terminal with no window in front of you.
        console_.set_echo_to_log(true);
    }

    if (desc_.terminal) terminal_.create();

    ok_ = true;
}

void App::register_commands() {
    console_.add_command("quit", "quit - close the program", &cmd_quit, this);
    console_.add_command("panel", "panel [on|off] - the developer panel", &cmd_panel, this);
}

bool App::begin_frame() {
    if (!ok_) return false;

    input_.begin_frame();
    window_.poll_events(input_);
    timer_.begin_frame();

    if (desc_.terminal) {
        std::string typed;
        while (terminal_.poll_line(typed)) console_.run(typed);
    }

    frame_ms_[frame_cursor_] = static_cast<float>(timer_.delta() * 1000.0);
    frame_cursor_            = (frame_cursor_ + 1) % frame_ms_.size();

    if (desc_.debug_ui) {
        debug_ui_.begin();
        // Read after begin(), so a panel that has the keyboard swallows the
        // key rather than toggling itself shut while text is being typed.
        if (desc_.debug_ui_key != Key::Unknown && !debug_ui_.wants_keyboard()
            && input_.pressed(desc_.debug_ui_key)) {
            debug_ui_.toggle_visible();
        }
    }

    glViewport(0, 0, window_.width(), window_.height());
    if (desc_.clear_each_frame) gfx::clear(desc_.clear_colour);

    ++frames_;

    // Checked last, so a frame that was asked to be the final one still gets
    // its input polled and its clock advanced -- which is what makes the
    // numbers a quit command reports be this frame's rather than the previous
    // one's.
    return !quitting();
}

void App::end_frame() {
    if (!ok_) return;
    if (desc_.debug_ui) debug_ui_.end();
    window_.swap();
}

int App::run(SceneStack& scenes) {
    while (begin_frame()) {
        scenes.update(dt());
        while (step_fixed()) scenes.fixed_update(fixed_dt());
        scenes.draw(alpha());

        // A stack that has emptied is a program with nothing left to show. The
        // alternative is drawing the clear colour forever, which is never what
        // was meant -- but it is a default rather than a law, because a game
        // that loads its first scene asynchronously starts out empty.
        if (desc_.quit_when_empty && scenes.empty() && !scenes.has_pending()) {
            request_quit();
        }

        end_frame();
    }
    return 0;
}

float App::aspect() const {
    const int height = window_.height();
    return height > 0 ? static_cast<float>(window_.width()) / static_cast<float>(height) : 1.0f;
}

std::span<const float> App::frame_times() const {
    return { frame_ms_.data(), frame_ms_.size() };
}

}  // namespace d1::game
