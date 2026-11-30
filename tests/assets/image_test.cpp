// tests/assets/image_test.cpp
//
// Every PNG here is built in this file rather than loaded from a fixture, and
// that is the point: the claims being checked are about *which byte comes out
// where*, so the test is only worth anything if it also says which byte went
// in. It also makes the awkward cases free — a truncated file, a corrupt one,
// sixteen bits a channel — which would otherwise be four more binary blobs in
// the repository that nobody could read.
//
// The encoder is about sixty lines and needs no compression library, because
// deflate has a "stored" block type that copies its input. A PNG written that
// way is larger and completely valid.

#include "d1/assets/image.h"
#include "d1/core/log.h"
#include "tests/test.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <vector>

using d1::assets::Image;

namespace {

struct QuietLog {
    d1::LogLevel previous = d1::log_min_level();
    QuietLog() { d1::log_set_min_level(d1::LogLevel::Off); }
    ~QuietLog() { d1::log_set_min_level(previous); }
};

// ------------------------------------------------------------ a tiny encoder

std::uint32_t crc32_of(const std::vector<std::uint8_t>& bytes) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::uint8_t byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (~(crc & 1u) + 1u));
        }
    }
    return ~crc;
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value >> 24));
    out.push_back(static_cast<std::uint8_t>(value >> 16));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value));
}

void put_chunk(std::vector<std::uint8_t>& out, const char (&tag)[5],
               const std::vector<std::uint8_t>& data) {
    put32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> tagged{ static_cast<std::uint8_t>(tag[0]),
                                      static_cast<std::uint8_t>(tag[1]),
                                      static_cast<std::uint8_t>(tag[2]),
                                      static_cast<std::uint8_t>(tag[3]) };
    tagged.insert(tagged.end(), data.begin(), data.end());
    out.insert(out.end(), tagged.begin(), tagged.end());
    put32(out, crc32_of(tagged));
}

// A zlib stream whose deflate blocks are all "stored": no compression, which
// is a legal encoding and removes any need for a compression library here.
std::vector<std::uint8_t> zlib_stored(const std::vector<std::uint8_t>& raw) {
    std::vector<std::uint8_t> out{ 0x78, 0x01 };  // deflate, 32 KB window, no dictionary

    std::size_t offset = 0;
    do {
        const std::size_t block = std::min<std::size_t>(raw.size() - offset, 65535);
        const bool        last  = (offset + block) >= raw.size();
        out.push_back(last ? 1 : 0);
        out.push_back(static_cast<std::uint8_t>(block));
        out.push_back(static_cast<std::uint8_t>(block >> 8));
        out.push_back(static_cast<std::uint8_t>(~block));
        out.push_back(static_cast<std::uint8_t>((~block) >> 8));
        out.insert(out.end(), raw.begin() + static_cast<long>(offset),
                   raw.begin() + static_cast<long>(offset + block));
        offset += block;
    } while (offset < raw.size());

    std::uint32_t a = 1, b = 0;
    for (std::uint8_t byte : raw) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    put32(out, (b << 16) | a);
    return out;
}

// colour_type: 0 greyscale, 2 rgb, 6 rgba. `rows` holds one row of pixel bytes
// each, top row first, with no filter byte — this adds them.
std::vector<std::uint8_t> make_png(int width, int height,
                                   const std::vector<std::vector<std::uint8_t>>& rows,
                                   int colour_type, int bit_depth = 8) {
    std::vector<std::uint8_t> raw;
    for (const std::vector<std::uint8_t>& row : rows) {
        raw.push_back(0);  // filter type 0: none
        raw.insert(raw.end(), row.begin(), row.end());
    }

    std::vector<std::uint8_t> header;
    put32(header, static_cast<std::uint32_t>(width));
    put32(header, static_cast<std::uint32_t>(height));
    header.push_back(static_cast<std::uint8_t>(bit_depth));
    header.push_back(static_cast<std::uint8_t>(colour_type));
    header.push_back(0);  // deflate
    header.push_back(0);  // no filtering beyond the per-row byte
    header.push_back(0);  // not interlaced

    std::vector<std::uint8_t> png{ 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    put_chunk(png, "IHDR", header);
    put_chunk(png, "IDAT", zlib_stored(raw));
    put_chunk(png, "IEND", {});
    return png;
}

std::span<const std::byte> as_bytes(const std::vector<std::uint8_t>& v) {
    return { reinterpret_cast<const std::byte*>(v.data()), v.size() };
}

// Four pixels, four colours, red in the top-left and nowhere else.
std::vector<std::uint8_t> corners_png() {
    return make_png(2, 2,
                    { { 255, 0, 0, 255, 0, 255, 0, 255 },
                      { 0, 0, 255, 255, 255, 255, 0, 255 } },
                    6);
}

}  // namespace

// The claim the whole 2D pipeline rests on. render2d committed to v increasing
// downward, so the decoder handing back the top row first is what makes a
// sprite sheet come out the right way up with nothing flipping it. If this
// ever reverses, every sprite in every game built on this engine stands on its
// head, and no unit test other than this one would say so.
D1_TEST(image_hands_back_the_top_row_first) {
    const std::optional<Image> image = Image::from_memory(as_bytes(corners_png()));
    REQUIRE(image.has_value());
    REQUIRE_EQ(image->width(), 2);
    REQUIRE_EQ(image->height(), 2);
    REQUIRE_EQ(image->channels(), 4);

    const std::uint8_t* top_left = image->pixel(0, 0);
    REQUIRE(top_left != nullptr);
    CHECK_EQ(int(top_left[0]), 255);
    CHECK_EQ(int(top_left[1]), 0);
    CHECK_EQ(int(top_left[2]), 0);

    // And the first byte of the buffer is that same pixel, so anything
    // uploading pixels() wholesale agrees with anything reading pixel().
    CHECK_EQ(int(image->pixels()[0]), 255);
    CHECK_EQ(int(image->pixels()[1]), 0);

    const std::uint8_t* bottom_left = image->pixel(0, 1);
    REQUIRE(bottom_left != nullptr);
    CHECK_EQ(int(bottom_left[2]), 255);  // blue
}

// Three claims about channel conversion, and the third is the trap: asking a
// colour image for one channel converts it to brightness rather than handing
// back red. A mask packed into the red channel read this way is wrong
// everywhere and looks plausible in the small.
D1_TEST(image_converts_channels_rather_than_selecting_them) {
    const std::vector<std::uint8_t> rgb = make_png(2, 1, { { 10, 20, 30, 40, 50, 60 } }, 2);

    const std::optional<Image> widened = Image::from_memory(as_bytes(rgb), 4);
    REQUIRE(widened.has_value());
    CHECK_EQ(widened->channels(), 4);
    CHECK_EQ(widened->source_channels(), 3);
    CHECK_EQ(int(widened->pixel(0, 0)[0]), 10);
    CHECK_EQ(int(widened->pixel(0, 0)[3]), 255);  // an opaque alpha is invented

    const std::optional<Image> grey = Image::from_memory(as_bytes(make_png(3, 1, { { 0, 128, 255 } }, 0)), 4);
    REQUIRE(grey.has_value());
    CHECK_EQ(grey->source_channels(), 1);
    CHECK_EQ(int(grey->pixel(1, 0)[0]), 128);  // replicated across r, g and b
    CHECK_EQ(int(grey->pixel(1, 0)[1]), 128);
    CHECK_EQ(int(grey->pixel(1, 0)[2]), 128);
    CHECK_EQ(int(grey->pixel(1, 0)[3]), 255);

    const std::optional<Image> luma = Image::from_memory(as_bytes(corners_png()), 1);
    REQUIRE(luma.has_value());
    CHECK_EQ(luma->channels(), 1);
    // Pure red is 255 in the red channel and 76 in brightness. 76 is the
    // answer, and it is the whole reason the header warns about this.
    CHECK_EQ(int(luma->pixel(0, 0)[0]), 76);
    CHECK_NE(int(luma->pixel(0, 0)[0]), 255);
}

// Sixteen bits a channel are truncated to eight without a word. An image
// authored at 16 bits for a height field arrives as a staircase, and the only
// warning anyone gets is this test and the line in the header it pins down.
D1_TEST(image_truncates_sixteen_bit_channels_silently) {
    const std::vector<std::uint8_t> deep =
        make_png(1, 1, { { 0xFF, 0xFF, 0x80, 0x00, 0x00, 0x00 } }, 2, 16);

    const std::optional<Image> image = Image::from_memory(as_bytes(deep), 4);
    REQUIRE(image.has_value());
    CHECK_EQ(int(image->pixel(0, 0)[0]), 255);  // 65535
    CHECK_EQ(int(image->pixel(0, 0)[1]), 128);  // 32768
    CHECK_EQ(int(image->pixel(0, 0)[2]), 0);
}

// One test over a table of rejected inputs, rather than one test each. What
// matters is that every one of them comes back as nothing rather than as a
// half-built image, and that none of them reads past the end of the buffer —
// which is what the sanitizers are here to say.
D1_TEST(image_rejects_what_is_not_an_image) {
    const QuietLog quiet;

    const std::vector<std::uint8_t> good = corners_png();

    std::vector<std::uint8_t> truncated_header(good.begin(), good.begin() + 20);
    std::vector<std::uint8_t> truncated_data(good.begin(), good.end() - 8);
    std::vector<std::uint8_t> text{ 'h', 'e', 'l', 'l', 'o', '\n' };
    std::vector<std::uint8_t> just_the_signature(good.begin(), good.begin() + 8);

    struct Case {
        const char*               name;
        std::vector<std::uint8_t> bytes;
        int                       channels;
    };

    const std::vector<Case> cases{
        { "nothing at all", {}, 4 },
        { "a text file", text, 4 },
        { "only the signature", just_the_signature, 4 },
        { "a truncated header", truncated_header, 4 },
        { "truncated pixel data", truncated_data, 4 },
        { "five channels asked for", good, 5 },
        { "a negative channel count", good, -1 },
    };

    for (const Case& c : cases) {
        const std::optional<Image> image = Image::from_memory(as_bytes(c.bytes), c.channels);
        CHECK(!image.has_value());
        if (image) d1::log_error("image test: {} was accepted", c.name);
    }

    // And the one that is *not* rejected, which is worth stating so that
    // nobody later reads the list above as "corrupt input is always caught":
    // stb_image does not verify PNG checksums, so a flipped byte in a header
    // CRC decodes into pixels rather than an error.
    std::vector<std::uint8_t> bad_crc = good;
    bad_crc[30] = static_cast<std::uint8_t>(bad_crc[30] ^ 0xFF);
    CHECK(Image::from_memory(as_bytes(bad_crc)).has_value());
}

// Reading one pixel past the right-hand edge is the same arithmetic as reading
// the first pixel of the next row: it does not crash, and it does not look
// wrong until it does. Every edge of the bounds check, including the two that
// are one past.
D1_TEST(image_pixel_lookup_checks_both_edges) {
    const std::optional<Image> image = Image::from_memory(as_bytes(corners_png()));
    REQUIRE(image.has_value());

    CHECK(image->pixel(1, 1) != nullptr);
    CHECK(image->pixel(2, 0) == nullptr);   // one past the right
    CHECK(image->pixel(0, 2) == nullptr);   // one past the bottom
    CHECK(image->pixel(-1, 0) == nullptr);
    CHECK(image->pixel(0, -1) == nullptr);

    // An empty image answers rather than indexing into nothing.
    const Image blank;
    CHECK(blank.pixel(0, 0) == nullptr);
    CHECK(blank.empty());
    CHECK_EQ(blank.byte_size(), 0u);
}

// from_pixels is the door images that were generated rather than decoded come
// in through, so the size it is promised has to be the size it gets.
D1_TEST(image_from_pixels_checks_the_size_it_was_promised) {
    const QuietLog quiet;

    std::vector<std::uint8_t> four{ 1, 2, 3, 4 };
    CHECK(!Image::from_pixels(four, 2, 2, 4).has_value());   // needs 16
    CHECK(!Image::from_pixels(four, 0, 1, 4).has_value());
    CHECK(!Image::from_pixels(four, 1, 1, 0).has_value());
    CHECK(!Image::from_pixels(four, 1, 1, 5).has_value());
    CHECK(!Image::from_pixels(four, -1, -1, 4).has_value());

    const std::optional<Image> ok = Image::from_pixels(four, 2, 2, 1);
    REQUIRE(ok.has_value());
    CHECK_EQ(ok->width(), 2);
    CHECK_EQ(ok->channels(), 1);
    CHECK_EQ(int(ok->pixel(1, 1)[0]), 4);
    CHECK_EQ(ok->source_channels(), 0);  // nothing was decoded, so nothing was in a file
}

// The path door, and the one thing it adds over the memory door: a file that
// is not there is nothing rather than a crash, and the bytes that are there
// reach the decoder unchanged.
D1_TEST(image_from_file_round_trips_through_the_disk) {
    const QuietLog quiet;

    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "d1_image_test_corners.png";
    const std::vector<std::uint8_t> png = corners_png();
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(png.data()), static_cast<long>(png.size()));
    }

    const std::optional<Image> image = Image::from_file(path);
    REQUIRE(image.has_value());
    CHECK_EQ(int(image->pixel(0, 0)[0]), 255);

    std::filesystem::remove(path);
    CHECK(!Image::from_file(path).has_value());
}
