// d1/core/file.h
//
// What it does: reads a whole file into memory, or writes one out.
//
// Why it exists: shaders, configs, models and save files all start here, and
// "open, check, read, close, handle the error" should be written once.
//
// How it connects: assets/ builds on these — assets::Image reads its bytes
// here rather than through stb_image's own file support, and a Registry key is
// turned into a path by asset_path() below. Paths go through std::filesystem so
// that Windows and Linux need no separate code.
//
// Returns std::optional: empty means it did not work. The reason is logged.

#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace d1 {

std::optional<std::string>            read_text_file(const std::filesystem::path& path);
std::optional<std::vector<std::byte>> read_binary_file(const std::filesystem::path& path);

bool write_text_file(const std::filesystem::path& path, std::string_view text);

// The same, except that the file at `path` is either the old contents or the
// new ones and never half of each. Writes a sibling temporary and renames it
// over the target, which std::filesystem::rename performs as one step on both
// platforms.
//
// Why it exists: a save file written in place is destroyed by anything that
// interrupts the write — a crash, a power cut, a full disk — and the player
// loses the game rather than the last few seconds of it. Step 20b measured what
// a truncated file does to a reader (nothing good: the reader survives, the
// data does not), so the fix belongs here, where the bytes are written, rather
// than in every format that ever writes one.
//
// The temporary is `path` with ".tmp" appended, in the same directory, because
// a rename across filesystems is a copy and is not atomic.
bool write_text_file_atomic(const std::filesystem::path& path, std::string_view text);

// ------------------------------------------------------------ asset paths
//
// Where the engine looks for shaders, textures, fonts and sounds.
//
// The default is baked in at build time and points at this repository's
// `assets/` folder, which is what makes hot reload work: a shader saved in an
// editor is the same file the running program re-reads. That is a development
// convenience, not how a game ships — a shipped game calls set_asset_root()
// once at startup with a folder next to its executable.

const std::filesystem::path& asset_root();
void                         set_asset_root(std::filesystem::path root);

// asset_root() / relative. Use it for everything under assets/:
//     read_text_file(asset_path("shaders/flat.vert"))
std::filesystem::path asset_path(std::string_view relative);

// The short form of a path, for error messages: "shaders/flat.vert" rather
// than the full absolute path. Lexical only — it touches no disk. Falls back
// to the path as given when it is not under the asset root.
std::string asset_label(const std::filesystem::path& path);

}  // namespace d1
