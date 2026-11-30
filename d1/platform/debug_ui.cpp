#include "d1/platform/debug_ui.h"

#include "d1/core/log.h"
#include "d1/core/console.h"
#include "d1/core/profiler.h"
#include "d1/platform/window.h"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace d1 {
namespace {

// Window hands every SDL event to this, before it makes any sense of them
// itself. It arrives as a void* because window.h is not allowed to know what
// an SDL_Event is; this file is.
void forward_event(void*, const void* sdl_event) {
    ImGui_ImplSDL3_ProcessEvent(static_cast<const SDL_Event*>(sdl_event));
}

}  // namespace

DebugUI::~DebugUI() {
    destroy();
}

bool DebugUI::create(Window& window, const char* settings_file) {
    if (created_) return true;
    if (!window.ok()) {
        log_error("debug UI: the window is not open, so there is nothing to attach to");
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();

    // Null means write nothing. ImGui's default is "imgui.ini", relative to the
    // working directory — so running the same program from two directories
    // leaves two files in two unrelated places. Opt in to persistence with a
    // real path, or do not persist.
    io.IniFilename = settings_file;
    io.LogFilename = nullptr;

    // The context is current, so SDL can be asked for the window rather than
    // Window having to widen its interface to hand over a pointer it keeps
    // private for good reasons.
    SDL_Window* sdl_window = SDL_GL_GetCurrentWindow();
    SDL_GLContext context  = SDL_GL_GetCurrentContext();
    if (sdl_window == nullptr || context == nullptr) {
        log_error("debug UI: no current GL context — create the window first");
        ImGui::DestroyContext();
        return false;
    }

    if (!ImGui_ImplSDL3_InitForOpenGL(sdl_window, context)) {
        log_error("debug UI: the SDL3 backend refused to start");
        ImGui::DestroyContext();
        return false;
    }

    // Matches the context in platform/window.cpp. ImGui asks for GLSL by
    // version string, and getting it wrong is a shader compile error at the
    // first frame rather than at startup.
    if (!ImGui_ImplOpenGL3_Init("#version 460 core")) {
        log_error("debug UI: the OpenGL backend refused to start");
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    window.set_event_hook(&forward_event, this);
    window_  = &window;
    created_ = true;

    log_info("debug UI ready — Dear ImGui {}", IMGUI_VERSION);
    return true;
}

void DebugUI::destroy() {
    if (!created_) return;

    // Unhook first. The window outlives this object in the usual case, and an
    // event arriving after the backend has shut down is a crash rather than a
    // warning.
    if (window_ != nullptr) window_->set_event_hook(nullptr, nullptr);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    window_  = nullptr;
    created_ = false;
}

void DebugUI::begin() {
    if (!created_) return;

    // While the window has the mouse captured, the cursor is hidden and locked
    // for looking around — there is no pointer on screen to click anything
    // with, and the motion arriving is "how far the player turned", not "where
    // the pointer is". Left alone, ImGui reads that motion anyway and its
    // invisible cursor wanders across the panel pressing things.
    //
    // Keyboard goes with it. If a text field had focus when the mouse was
    // captured it would keep swallowing keys, so flying forward would type W
    // into a debug console instead. NoKeyboard clears that focus rather than
    // merely ignoring the keys.
    //
    // Doing this here rather than in each example is deliberate: it is the kind
    // of thing every one of them would have to remember, and forget.
    ImGuiIO&  io       = ImGui::GetIO();
    const bool captured = window_ != nullptr && window_->mouse_captured();
    if (captured) {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoKeyboard;
    } else {
        io.ConfigFlags &= ~(ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoKeyboard);
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void DebugUI::end() {
    if (!created_) return;
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool DebugUI::wants_mouse() const {
    return created_ && visible_ && ImGui::GetIO().WantCaptureMouse;
}

bool DebugUI::wants_keyboard() const {
    return created_ && visible_ && ImGui::GetIO().WantCaptureKeyboard;
}

// ---------------------------------------------------------------------------
// The overlay

void fps_overlay(double fps, double frame_ms, Corner corner) {
    // Pinned to a corner of the viewport with a margin, rather than left where
    // the user last dragged it: it is furniture, not a window.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float          margin   = 8.0f;

    const bool right  = corner == Corner::TopRight || corner == Corner::BottomRight;
    const bool bottom = corner == Corner::BottomLeft || corner == Corner::BottomRight;

    // `pivot` is which corner of the overlay lands on the position. Anchoring
    // the right-hand corners by their own right edge is what keeps the text from
    // growing off the screen when the frame rate reaches four digits.
    const ImVec2 position(viewport->WorkPos.x + (right ? viewport->WorkSize.x - margin : margin),
                          viewport->WorkPos.y + (bottom ? viewport->WorkSize.y - margin : margin));
    const ImVec2 pivot(right ? 1.0f : 0.0f, bottom ? 1.0f : 0.0f);

    ImGui::SetNextWindowPos(position, ImGuiCond_Always, pivot);
    ImGui::SetNextWindowBgAlpha(0.45f);   // readable over both a bright and a dark scene

    // NoInputs is the one that matters: it makes the overlay invisible to the
    // mouse, so WantCaptureMouse stays false underneath it and a click meant for
    // the world is not eaten by a frame counter.
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoFocusOnAppearing;

    if (ImGui::Begin("##fps_overlay", nullptr, flags)) {
        ImGui::Text("%.0f fps   %.2f ms", fps, frame_ms);
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// The console window

namespace {

// ImGui calls this while the text field has focus, for the keys it cannot
// handle itself: up and down for history, tab for completion. The callback is
// how a text field gets to behave like a shell rather than a form.
int console_input_callback(ImGuiInputTextCallbackData* data) {
    Console& console = *static_cast<Console*>(data->UserData);

    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        const int direction = data->EventKey == ImGuiKey_UpArrow ? -1 : 1;
        const std::string_view recalled = console.recall(direction);

        data->DeleteChars(0, data->BufTextLen);
        if (!recalled.empty()) {
            data->InsertChars(0, recalled.data(), recalled.data() + recalled.size());
        }
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        const std::string completed =
            console.complete(std::string_view(data->Buf, static_cast<size_t>(data->BufTextLen)));
        if (static_cast<int>(completed.size()) != data->BufTextLen) {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, completed.c_str());
        }
    }
    return 0;
}

}  // namespace

void ConsoleWindow::draw(Console& console) {
    if (!open) return;

    ImGui::SetNextWindowSize(ImVec2(620, 340), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("console", &open)) {
        ImGui::End();
        return;
    }
    draw_contents(console);
    ImGui::End();
}

void ConsoleWindow::draw_contents(Console& console) {
    // The output scrolls; the input stays put. Reserving a row for the input
    // first is what stops the text field being pushed off the bottom as output
    // grows.
    const float input_height = ImGui::GetFrameHeightWithSpacing();
    if (ImGui::BeginChild("output", ImVec2(0, -input_height), ImGuiChildFlags_None,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        for (const std::string& line : console.lines()) {
            // Echoed commands and complaints are tinted so the eye can find
            // them in a wall of output.
            const bool is_echo  = line.starts_with("> ");
            const bool is_error = line.starts_with("unknown command");
            if (is_echo) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.8f, 1.0f, 1.0f));
            if (is_error) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.6f, 0.5f, 1.0f));
            ImGui::TextUnformatted(line.c_str());
            if (is_echo || is_error) ImGui::PopStyleColor();
        }
        // Follow new output only when already at the bottom, so scrolling back
        // to read something is not fought by every new line.
        if (scroll_to_bottom || ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0f);
        }
        scroll_to_bottom = false;
    }
    ImGui::EndChild();

    ImGui::Separator();
    ImGui::SetNextItemWidth(-1.0f);

    const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue |
                                      ImGuiInputTextFlags_CallbackHistory |
                                      ImGuiInputTextFlags_CallbackCompletion;

    if (ImGui::InputText("##console_input", input, sizeof(input), flags, &console_input_callback,
                         &console)) {
        console.run(input);
        input[0]         = '\0';
        scroll_to_bottom = true;
        ImGui::SetKeyboardFocusHere(-1);   // keep typing without clicking again
    }
}

// ---------------------------------------------------------------------------
// The profiler window

void ProfilerWindow::draw(const Profiler& profiler) {
    if (!open) return;

    ImGui::SetNextWindowSize(ImVec2(460, 400), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("profiler", &open)) {
        ImGui::End();
        return;
    }
    draw_contents(profiler);
    ImGui::End();
}

void ProfilerWindow::draw_contents(const Profiler& profiler) {
    ImGui::Text("frame %.2f ms", profiler.frame_ms());
    ImGui::SameLine();
    ImGui::TextDisabled("(%.0f fps)", profiler.frame_ms() > 0.0 ? 1000.0 / profiler.frame_ms() : 0.0);

    const std::span<const float> history = profiler.history();
    ImGui::PlotLines("##frames", history.data(), static_cast<int>(history.size()),
                     profiler.history_cursor(), nullptr, 0.0f, 33.0f, ImVec2(0, 60));

    ImGui::Checkbox("sort by own time", &sort_by_self);
    ImGui::SameLine();
    ImGui::Checkbox("show nesting", &show_tree);

    if (!profiler.enabled()) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "profiling is switched off");
    }

    // Sorted into a local list rather than reordering the profiler's own, which
    // is const here for a reason: drawing must not change what was measured.
    std::vector<const ProfileScope*> ordered;
    ordered.reserve(profiler.scopes().size());
    for (const ProfileScope& scope : profiler.scopes()) ordered.push_back(&scope);

    if (sort_by_self) {
        std::sort(ordered.begin(), ordered.end(),
                  [](const ProfileScope* a, const ProfileScope* b) {
                      return a->self_ms() > b->self_ms();
                  });
    }

    if (ImGui::BeginTable("scopes", 4,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("scope");
        ImGui::TableSetupColumn("own ms");
        ImGui::TableSetupColumn("total ms");
        ImGui::TableSetupColumn("calls");
        ImGui::TableHeadersRow();

        for (const ProfileScope* scope : ordered) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();

            // Indenting by depth only makes sense in the order things
            // happened; once sorted by cost the nesting is no longer a tree, so
            // the indent would be a lie.
            const bool indent = show_tree && !sort_by_self && scope->depth > 0;
            if (indent) ImGui::Indent(static_cast<float>(scope->depth) * 12.0f);
            ImGui::TextUnformatted(scope->name);
            if (indent) ImGui::Unindent(static_cast<float>(scope->depth) * 12.0f);

            ImGui::TableNextColumn();
            ImGui::Text("%.3f", scope->self_ms());
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%.3f", scope->inclusive_ms);
            ImGui::TableNextColumn();
            ImGui::Text("%d", scope->calls);
        }
        ImGui::EndTable();
    }

    if (profiler.scopes().empty()) {
        ImGui::TextDisabled("nothing measured this frame");
    }
}

}  // namespace d1
