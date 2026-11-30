// The one translation unit that turns stb_truetype.h from a set of
// declarations into actual code. Single-header libraries work this way: every
// file that wants the declarations includes the header, and exactly one
// defines STB_TRUETYPE_IMPLEMENTATION first.
//
// It lives here, in third_party/, and is built as its own CMake target so our
// warning flags do not apply to code we did not write — the same arrangement
// glad and imgui have.
//
// The four things it would otherwise reach for are redirected at our own
// choices, which is what keeps architecture rule 6 honest: every include
// stb_truetype makes is behind an #ifndef, so naming them here means the
// library pulls in nothing we have not agreed to.

// Not STBTT_STATIC: that makes every symbol internal to this one translation
// unit, which only works when the implementation and everything using it are
// the same file. Here d1/render2d/font.cpp is a different file, so the symbols
// have to be visible — they live in libstb.a and nothing else in the engine
// refers to them.
#define STB_TRUETYPE_IMPLEMENTATION

#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>

#define STBTT_assert(x) assert(x)

#include "stb/stb_truetype.h"
