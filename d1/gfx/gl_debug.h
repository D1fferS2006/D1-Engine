// d1/gfx/gl_debug.h
//
// What it does: asks the OpenGL driver to report its own errors to us as
// plain English, and prints which GL implementation we actually got.
//
// Why it exists: without it, a wrong GL call fails silently and you diagnose
// it by staring at a black screen. With it, the driver says what was wrong
// and we print it the moment it happens. This is the single highest-value
// hundred lines in a hand-written renderer.
//
// How it connects: call print_gl_info() and enable_debug_output() once, right
// after a Window exists. Everything drawn afterwards is covered for free.
//
// Note: printing goes through stdio here because core/log does not exist yet
// (it arrives in step 2). This file gets one line changed when it does.

#pragma once

namespace d1::gfx {

// Prints vendor, renderer, GL version and GLSL version. On this machine that
// doubles as a quick check of which driver is really in use.
void print_gl_info();

// Installs a KHR_debug callback. Requires a debug context (WindowDesc::gl_debug).
// Safe to call on a driver that doesn't support it — it says so and returns.
void enable_debug_output();

}  // namespace d1::gfx
