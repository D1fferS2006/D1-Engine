#include "d1/platform/file_watch.h"

#include "d1/core/clock.h"

namespace d1 {
namespace {

// The timestamp, or a default-constructed one if the file is not there. An
// editor saving atomically — write a temporary, rename it over the target —
// leaves a window of a millisecond or two where the path does not exist, and
// hitting that window must not look like an error.
std::filesystem::file_time_type stamp_of(const std::filesystem::path& path) {
    std::error_code ec;  // the non-throwing overload: missing file is normal here
    const std::filesystem::file_time_type t = std::filesystem::last_write_time(path, ec);
    return ec ? std::filesystem::file_time_type{} : t;
}

}  // namespace

FileWatch::FileWatch(std::filesystem::path path, double poll_interval)
    : path_(std::move(path)),
      stamp_(stamp_of(path_)),
      poll_interval_(poll_interval),
      next_poll_(now_seconds() + poll_interval) {}

bool FileWatch::changed() {
    if (path_.empty()) return false;

    const double now = now_seconds();
    if (now < next_poll_) return false;
    next_poll_ = now + poll_interval_;

    const std::filesystem::file_time_type stamp = stamp_of(path_);

    // A vanished file reads as the default timestamp. Reporting that as a
    // change would ask the caller to reload a file that is not there, so it
    // waits instead — the rename lands within a poll or two.
    if (stamp == std::filesystem::file_time_type{}) return false;

    if (stamp == stamp_) return false;
    stamp_ = stamp;
    return true;
}

}  // namespace d1
