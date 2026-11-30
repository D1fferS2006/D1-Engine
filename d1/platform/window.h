// d1/platform/window.h
//
// What it does: opens one operating-system window with an OpenGL 4.6 core
// context attached, pumps the event queue, and presents finished frames.
//
// Why it exists: this is the only place in the engine allowed to know that
// SDL exists. Everything above asks the Window for its size, for whether the
// user wants to quit, and for a frame to be shown. If SDL is ever replaced,
// this file changes and nothing else does.
//
// How it connects: gfx/ draws into the context this creates; game/ drives the
// loop that calls poll_events() and swap().

#pragma once

// Neither SDL nor OpenGL appears in this header, on purpose — README.md
// architectural rule 6. Forward declarations let us hold the pointers without
// leaking those headers into every file that includes us.
struct SDL_Window;
struct SDL_GLContextState;

namespace d1 {

class Input;

struct WindowDesc {
    const char* title    = "d1";
    int         width    = 1280;
    int         height   = 720;
    bool        vsync    = true;
    bool        gl_debug = true;  // ask the driver for a debug context

    // Esc closes the window. A convenience for examples and tools, and the
    // wrong default for a game — Esc normally opens a menu — so a game turns
    // it off and decides for itself from Input.
    bool close_on_escape = true;
};

class Window {
public:
    explicit Window(const WindowDesc& desc);
    ~Window();

    // A window owns an OS handle and a GPU context; copying it would mean two
    // objects believing they own one thing. Deleted rather than defined.
    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;

    // False if the window could not be created. Check this before anything else.
    bool ok() const { return window_ != nullptr; }

    bool should_close() const { return should_close_; }
    void request_close() { should_close_ = true; }

    // Drains the event queue. The overload taking an Input also translates
    // every key, mouse and gamepad event into it — there is one SDL queue, so
    // there is one place that reads it.
    void poll_events();
    void poll_events(Input& input);
    void swap();

    // Hides the cursor and locks it to this window, so the mouse reports how
    // far it moved rather than where it is. What a first-person camera needs,
    // and the state a menu has to turn back off.
    void set_mouse_captured(bool captured);
    bool mouse_captured() const { return mouse_captured_; }

    // Whether typed characters arrive in Input::text(). Off by default: while
    // it is on, the operating system may swallow keys for accents and input
    // methods, which a movement binding must not go through.
    void set_text_input(bool enabled);
    bool text_input() const { return text_input_; }

    int width()  const { return width_; }
    int height() const { return height_; }

    // Lets one more listener see every event, without this header learning what
    // an event is. There is exactly one SDL queue and Window drains it, so
    // anything else that needs the raw events — Dear ImGui's backend is the
    // only such thing, and it wants clicks and typing aimed at its windows —
    // has to be handed them from here.
    //
    // The event arrives as a const void*, which is an SDL_Event. That is ugly
    // and deliberate: a typed parameter would put SDL in this header and break
    // the rule the file exists to keep. Only platform/ code should ever install
    // one of these, since only platform/ is allowed to know what to cast it to.
    using EventHook = void (*)(void* user, const void* sdl_event);
    void set_event_hook(EventHook hook, void* user);

private:
    void pump(Input* input);

    EventHook event_hook_      = nullptr;
    void*     event_hook_user_ = nullptr;

    SDL_Window*         window_       = nullptr;
    SDL_GLContextState* gl_context_   = nullptr;
    bool                should_close_ = false;
    int                 width_        = 0;
    int                 height_       = 0;
    bool                close_on_escape_ = true;
    bool                mouse_captured_  = false;
    bool                text_input_      = false;
};

}  // namespace d1
