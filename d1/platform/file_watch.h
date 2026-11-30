// d1/platform/file_watch.h
//
// What it does: answers one question — has this file changed since I last
// asked? It does that by reading the file's last-modified timestamp.
//
// Why it exists: hot reload. Edit a shader, save it, and the running program
// picks it up without a restart. That turns "change a number, rebuild, relaunch,
// navigate back to what you were looking at" into "change a number", which is
// the difference between tuning something and not bothering.
//
// Why polling: operating systems have push-based APIs for this — inotify on
// Linux, ReadDirectoryChangesW on Windows — and they are two separate
// implementations, each with its own failure modes, to save a few timestamp
// reads a second. At the scale of "a handful of shaders", asking the disk is
// free and the code is forty lines that behave identically on both platforms.
// If a project ever watches a thousand files, this is where that changes.
//
// How it connects: gfx/Shader owns one of these per source file, and since
// step 19 assets/Registry owns one per *file an asset was read from* — two for
// a shader, one for a texture, and however many a model turns out to need.

#pragma once

#include <filesystem>

namespace d1 {

class FileWatch {
public:
    FileWatch() = default;

    // Records the file's current timestamp, so the first changed() call
    // reports only changes made after this point. A path that does not exist
    // is not an error — it is a file that has not been written yet, and it
    // will report as changed once it appears.
    explicit FileWatch(std::filesystem::path path, double poll_interval = 0.25);

    // True exactly once per change. Cheap to call every frame: it only touches
    // the disk when poll_interval seconds have passed since the last look.
    bool changed();

    const std::filesystem::path& path() const { return path_; }
    bool watching() const { return !path_.empty(); }

private:
    std::filesystem::path           path_;
    std::filesystem::file_time_type stamp_{};
    double                          poll_interval_ = 0.25;
    double                          next_poll_     = 0.0;
};

}  // namespace d1
