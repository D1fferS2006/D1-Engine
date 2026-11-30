// tests/core/file_test.cpp
//
// These tests touch the real filesystem, in the system temp directory, and
// clean up after themselves. A failed read is supposed to log an error, so the
// log is muted around the cases that expect one — otherwise the test output
// fills with errors that are actually the passing result.

#include "d1/core/file.h"
#include "d1/core/log.h"
#include "tests/test.h"

#include <filesystem>
#include <string>

namespace {

std::filesystem::path temp_path(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

// Silences the log for as long as it is alive, then puts the level back.
struct QuietLog {
    d1::LogLevel previous = d1::log_min_level();
    QuietLog() { d1::log_set_min_level(d1::LogLevel::Off); }
    ~QuietLog() { d1::log_set_min_level(previous); }
};

}  // namespace

D1_TEST(file_text_round_trip) {
    const std::filesystem::path path = temp_path("d1_test_round_trip.txt");
    const std::string original = "line one\nline two\n\nline four with trailing spaces   \n";

    REQUIRE(d1::write_text_file(path, original));

    const auto read_back = d1::read_text_file(path);
    REQUIRE(read_back.has_value());
    CHECK_EQ(*read_back, original);

    std::filesystem::remove(path);
}

D1_TEST(file_empty_file_reads_as_empty_not_missing) {
    // An empty file and a missing file must not look the same: one is a valid
    // empty string, the other is nullopt.
    const std::filesystem::path path = temp_path("d1_test_empty.txt");
    REQUIRE(d1::write_text_file(path, ""));

    const auto read_back = d1::read_text_file(path);
    REQUIRE(read_back.has_value());
    CHECK(read_back->empty());

    std::filesystem::remove(path);
}

D1_TEST(file_binary_round_trip_keeps_every_byte) {
    const std::filesystem::path path = temp_path("d1_test_binary.bin");

    // Includes a zero byte, which is where a read that stops at a terminator
    // would go wrong, and bytes above 127, where a signed char would.
    const std::string payload("head\0\x01\xff\xfemiddle\0tail", 19);
    REQUIRE(d1::write_text_file(path, payload));

    const auto bytes = d1::read_binary_file(path);
    REQUIRE(bytes.has_value());
    REQUIRE_EQ(bytes->size(), payload.size());
    for (size_t i = 0; i < payload.size(); ++i)
        CHECK_EQ(static_cast<unsigned>((*bytes)[i]),
                 static_cast<unsigned>(static_cast<unsigned char>(payload[i])));

    std::filesystem::remove(path);
}

D1_TEST(file_missing_file_returns_nothing) {
    const QuietLog quiet;
    const std::filesystem::path path = temp_path("d1_test_does_not_exist.txt");
    std::filesystem::remove(path);

    CHECK(!d1::read_text_file(path).has_value());
    CHECK(!d1::read_binary_file(path).has_value());
}

D1_TEST(file_write_to_a_missing_directory_fails) {
    const QuietLog quiet;
    const std::filesystem::path path =
        temp_path("d1_test_no_such_directory") / "nested" / "file.txt";

    // Reports failure rather than throwing or silently doing nothing.
    CHECK(!d1::write_text_file(path, "should not land"));
}

D1_TEST(file_write_replaces_existing_content) {
    const std::filesystem::path path = temp_path("d1_test_overwrite.txt");

    REQUIRE(d1::write_text_file(path, "a much longer first version of the file"));
    REQUIRE(d1::write_text_file(path, "short"));

    const auto read_back = d1::read_text_file(path);
    REQUIRE(read_back.has_value());
    CHECK_EQ(*read_back, "short");  // not "shortr version of the file"

    std::filesystem::remove(path);
}
