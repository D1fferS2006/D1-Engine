// third_party/imgui/imconfig.h
//
// **This file is ours, not Dear ImGui's.** ImGui's own version is kept beside
// it as imconfig.h.original, unmodified, so the two can be compared when a new
// version is vendored. Everything else in this folder is untouched upstream
// v1.92.9b, which is what makes updating it a matter of copying files over and
// re-reading this one file.
//
// The settings below come out of the audit done before ImGui was vendored
// (2026-09-14, tarball sha256 21d8a0a5…422d7f99). That audit found no network
// code, no dynamic loading and no telemetry; the only large encoded blob is a
// font. Three defaults were still worth changing, and they are changed here.

#pragma once

// ---------------------------------------------------------------------------
// 1. No launching other programs.
//
// By default ImGui installs a handler that fork()s and execvp()s `xdg-open` on
// Linux, or ShellExecuteW on Windows, so that a link widget can open a URL in
// the browser. It is only *called* when something clicks such a widget, and we
// will never create one — but it is compiled in and wired up regardless, and a
// developer overlay that is able to start processes is not a capability this
// engine has any use for. Off.
//
// (An earlier note claimed this was needed to satisfy architecture rule 6, "no
// OS headers outside d1/platform/". That was imprecise: rule 6 governs our own
// code in d1/, and every dependency in third_party/ includes OS headers — SDL
// and glad both do. The reason to switch this off is the capability itself,
// not the rule.)
#define IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS

// ---------------------------------------------------------------------------
// 2. Use glad, not ImGui's own GL loader.
//
// The OpenGL backend bundles imgui_impl_opengl3_loader.h and uses it unless
// told otherwise. We already load GL through glad, and two loaders in one
// binary means two sets of function pointers, each initialised at a different
// time — which works right up until one of them is the one that was not.
#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM
#include <glad/gl.h>

// ---------------------------------------------------------------------------
// 3. Keep the API current.
//
// Obsolete functions are kept around for a couple of years after they are
// renamed. Compiling without them means a rename is a build error now rather
// than a surprise at the next update.
#define IMGUI_DISABLE_OBSOLETE_FUNCTIONS

// ---------------------------------------------------------------------------
// Not set, and why:
//
// The third audit finding was that ImGui writes `imgui.ini` into whatever
// directory the program was launched from. That is a *runtime* setting rather
// than a compile-time one, so it is handled where the context is created
// rather than here — see d1/platform/debug_ui.cpp.
//
// IMGUI_DISABLE_WIN32_FUNCTIONS is deliberately left off. It would drop
// clipboard and IME support on Windows, and being unable to paste into a debug
// console is a real loss for no gain: the win32 code it enables is clipboard
// and input method handling, nothing more.
