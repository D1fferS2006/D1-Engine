#include "d1/core/file.h"

#include "d1/core/log.h"

#include <fstream>

namespace d1 {

std::optional<std::string> read_text_file(const std::filesystem::path& path) {
    // Opened in binary mode on purpose: text mode on Windows silently rewrites
    // line endings, which corrupts anything whose byte count has to be exact.
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log_error("read_text_file: cannot open {}", path.string());
        return std::nullopt;
    }

    std::string contents((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
    if (in.bad()) {
        log_error("read_text_file: read failed on {}", path.string());
        return std::nullopt;
    }
    return contents;
}

std::optional<std::vector<std::byte>> read_binary_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        log_error("read_binary_file: cannot open {}", path.string());
        return std::nullopt;
    }

    // Opened at the end, so the current position is the size.
    const std::streamsize size = in.tellg();
    if (size < 0) {
        log_error("read_binary_file: cannot size {}", path.string());
        return std::nullopt;
    }
    in.seekg(0, std::ios::beg);

    std::vector<std::byte> bytes(static_cast<size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        log_error("read_binary_file: read failed on {}", path.string());
        return std::nullopt;
    }
    return bytes;
}

bool write_text_file(const std::filesystem::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        log_error("write_text_file: cannot open {}", path.string());
        return false;
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        log_error("write_text_file: write failed on {}", path.string());
        return false;
    }
    return true;
}

bool write_text_file_atomic(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::path tmp = path;
    tmp += ".tmp";

    // Scoped so the stream is closed — and therefore flushed — before the
    // rename. Renaming a file still open for writing is how a "successful"
    // atomic write ends up empty.
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            log_error("write_text_file_atomic: cannot open {}", tmp.string());
            return false;
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out) {
            log_error("write_text_file_atomic: write failed on {}", tmp.string());
            out.close();
            std::error_code ignored;
            std::filesystem::remove(tmp, ignored);
            return false;
        }
    }

    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        log_error("write_text_file_atomic: cannot replace {} ({})", path.string(), ec.message());
        std::error_code ignored;
        std::filesystem::remove(tmp, ignored);
        return false;
    }
    return true;
}

// ------------------------------------------------------------ asset paths

namespace {

// D1_ASSET_ROOT is set by CMake and points at <repo>/assets/. The fallback
// keeps the file compilable on its own, and makes a missing definition show
// up as "cannot open assets/shaders/x.vert" rather than something stranger.
std::filesystem::path& asset_root_storage() {
#ifdef D1_ASSET_ROOT
    static std::filesystem::path root = D1_ASSET_ROOT;
#else
    static std::filesystem::path root = "assets";
#endif
    return root;
}

}  // namespace

const std::filesystem::path& asset_root() { return asset_root_storage(); }

void set_asset_root(std::filesystem::path root) { asset_root_storage() = std::move(root); }

std::filesystem::path asset_path(std::string_view relative) {
    return asset_root() / std::filesystem::path(relative);
}

std::string asset_label(const std::filesystem::path& path) {
    // lexically_relative does the string arithmetic without asking the disk
    // anything, so this is safe to call on a file that no longer exists — the
    // case an error message is most likely to be about.
    const std::filesystem::path rel = path.lexically_relative(asset_root());

    // Empty means the two paths share no root; a leading ".." means the file
    // is outside assets/. Neither is shorter or clearer than the original.
    if (rel.empty() || rel.begin()->string() == "..") return path.string();

    return rel.generic_string();  // forward slashes on both platforms
}

}  // namespace d1
