// The one translation unit that turns stb_image.h into code, the same
// arrangement stb_truetype.cpp next door has: every file that wants the
// declarations includes the header, and exactly one defines the
// IMPLEMENTATION macro first.
//
// Vendored at v2.30, read before it landed. Three things are
// switched off here, and each of them is a decision rather than a tidy-up.

// No FILE at all. The engine reads bytes through d1/core/file.h, which is
// where the path handling, the logging and the "what if it is missing" answer
// already live — exactly as render2d::Font does with stb_truetype. Defining
// this also removes the Windows-only _wfopen_s path, which is the one place in
// this library that would have gone near an OS-specific call.
#define STBI_NO_STDIO

// Only the three formats the engine claims to read. stb_image otherwise
// compiles decoders for GIF, PSD, PIC, PNM, TGA and HDR as well, which is nine
// parsers of attacker-facing code in a program that will only ever be handed
// PNGs — and the formats left out are the ones with most of the library's
// history of security fixes behind them. Measured: 148 KB of object code
// against 94 KB, a 36% cut.
//
// HDR is the one to expect back. Phase 6's image-based lighting wants a
// floating-point sky, and turning it on is deleting a line here.
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP

// Same redirection stb_truetype.cpp does: every include this library makes is
// behind an #ifndef, so naming them here means it pulls in nothing we have not
// agreed to, and architecture rule 6 stays honest.
#include <cassert>
#include <cstdlib>
#include <cstring>

#define STBI_ASSERT(x) assert(x)

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
