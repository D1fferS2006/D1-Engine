// tests/platform/file_watch_test.cpp
//
// These touch the real filesystem, in the system temp directory.
//
// Nothing here sleeps. A test that waited for a timestamp to move would be slow
// and, worse, would fail occasionally on a filesystem with coarse timestamps.
// Setting last_write_time directly asks the same question — "did the stamp
// change?" — with no dependence on how fast the machine is.

#include "d1/platform/file_watch.h"
#include "d1/core/file.h"
#include "tests/test.h"

#include <chrono>
#include <filesystem>

namespace {

std::filesystem::path temp_path(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

// Moves the file's modification time forward, the way saving it would.
void touch_forward(const std::filesystem::path& path) {
    const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(path);
    std::filesystem::last_write_time(path, stamp + std::chrono::seconds(2));
}

}  // namespace

D1_TEST(file_watch_reports_a_change_once) {
    const std::filesystem::path path = temp_path("d1_test_watch_once.txt");
    REQUIRE(d1::write_text_file(path, "first"));

    d1::FileWatch watch(path, 0.0);  // no poll interval, so every call looks
    CHECK(!watch.changed());         // nothing has happened yet

    touch_forward(path);
    CHECK(watch.changed());   // the change is reported
    CHECK(!watch.changed());  // and only once

    std::filesystem::remove(path);
}

D1_TEST(file_watch_ignores_a_rewrite_with_the_same_timestamp) {
    // The timestamp is the whole mechanism, so this is what it cannot see: a
    // file whose contents change without its stamp moving. Worth pinning down
    // as intended behaviour rather than discovering it as a bug later.
    const std::filesystem::path path = temp_path("d1_test_watch_same_stamp.txt");
    REQUIRE(d1::write_text_file(path, "first"));

    const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(path);
    d1::FileWatch watch(path, 0.0);

    REQUIRE(d1::write_text_file(path, "second, different length"));
    std::filesystem::last_write_time(path, stamp);  // put it back

    CHECK(!watch.changed());

    std::filesystem::remove(path);
}

D1_TEST(file_watch_waits_for_a_file_that_does_not_exist_yet) {
    const std::filesystem::path path = temp_path("d1_test_watch_appears.txt");
    std::filesystem::remove(path);

    d1::FileWatch watch(path, 0.0);
    CHECK(watch.watching());
    CHECK(!watch.changed());  // missing is not an error, and not a change

    REQUIRE(d1::write_text_file(path, "here now"));
    CHECK(watch.changed());  // appearing is

    std::filesystem::remove(path);
}

D1_TEST(file_watch_does_not_report_a_file_that_vanishes) {
    // An editor saving atomically writes a temporary and renames it over the
    // target, and the target does not exist for a moment in between. Reporting
    // that as a change would ask a caller to reload a file that is not there.
    const std::filesystem::path path = temp_path("d1_test_watch_vanishes.txt");
    REQUIRE(d1::write_text_file(path, "here"));

    d1::FileWatch watch(path, 0.0);
    std::filesystem::remove(path);

    CHECK(!watch.changed());

    // And when it comes back, that is a change.
    REQUIRE(d1::write_text_file(path, "back again"));
    CHECK(watch.changed());

    std::filesystem::remove(path);
}

D1_TEST(file_watch_default_constructed_watches_nothing) {
    d1::FileWatch watch;
    CHECK(!watch.watching());
    CHECK(!watch.changed());
    CHECK(watch.path().empty());
}

D1_TEST(file_watch_respects_its_poll_interval) {
    // A long interval means the disk is not touched again yet, so a change made
    // immediately afterwards is not seen until the interval has passed. This is
    // the behaviour that makes calling changed() every frame cheap.
    const std::filesystem::path path = temp_path("d1_test_watch_interval.txt");
    REQUIRE(d1::write_text_file(path, "first"));

    d1::FileWatch watch(path, 3600.0);
    touch_forward(path);
    CHECK(!watch.changed());

    std::filesystem::remove(path);
}
