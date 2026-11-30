#include "d1/render2d/text.h"

#include <cstddef>

namespace d1::render2d {
namespace {

constexpr std::uint32_t replacement = 0xfffd;   // the "something was wrong here" glyph

bool is_continuation(unsigned char byte) { return (byte & 0xc0) == 0x80; }

// Where a line can break. Only spaces and tabs, which is wrong for Chinese and
// for hyphenated words and is deliberately not solved here — proper line
// breaking is the Unicode algorithm, and that is a project of its own.
bool breakable(std::uint32_t codepoint) { return codepoint == ' ' || codepoint == '\t'; }

// One line's worth of bookkeeping, kept while laying out so that alignment can
// shift a finished line without laying it out again.
struct Line {
    size_t first = 0;   // index into the placed glyphs
    size_t count = 0;
    float  width = 0.0f;
};

}  // namespace

// ------------------------------------------------------------------- UTF-8

int utf8_length(std::uint32_t codepoint) {
    if (codepoint <= 0x7f) return 1;
    if (codepoint <= 0x7ff) return 2;
    if (codepoint <= 0xffff) return 3;
    if (codepoint <= 0x10ffff) return 4;
    return 0;
}

std::uint32_t decode_utf8(std::string_view text, size_t& cursor) {
    if (cursor >= text.size()) return 0;

    const auto byte_at = [&](size_t index) {
        return static_cast<unsigned char>(text[index]);
    };

    const unsigned char first = byte_at(cursor);

    // One byte, the common case, and the only one worth being fast.
    if (first < 0x80) {
        ++cursor;
        return first;
    }

    int           length = 0;
    std::uint32_t value  = 0;
    if ((first & 0xe0) == 0xc0) {
        length = 2;
        value  = first & 0x1fu;
    } else if ((first & 0xf0) == 0xe0) {
        length = 3;
        value  = first & 0x0fu;
    } else if ((first & 0xf8) == 0xf0) {
        length = 4;
        value  = first & 0x07u;
    } else {
        // A continuation byte with nothing to continue, or 0xf8 and above,
        // which no valid UTF-8 uses. Advance by one: standing still here is
        // how a corrupt string becomes an infinite loop.
        ++cursor;
        return replacement;
    }

    if (cursor + static_cast<size_t>(length) > text.size()) {
        ++cursor;
        return replacement;
    }

    for (int i = 1; i < length; ++i) {
        const unsigned char next = byte_at(cursor + static_cast<size_t>(i));
        if (!is_continuation(next)) {
            ++cursor;
            return replacement;
        }
        value = (value << 6) | (next & 0x3fu);
    }

    // Overlong encodings and values past the end of Unicode. Both are invalid
    // and both are worth rejecting rather than passing on: an overlong form is
    // the classic way a filter gets bypassed.
    const int shortest = utf8_length(value);
    if (shortest != length || value > 0x10ffff) {
        ++cursor;
        return replacement;
    }

    cursor += static_cast<size_t>(length);
    return value;
}

// ------------------------------------------------------------------ layout

TextMetrics layout_text(const TextStyle& style, std::string_view text,
                        std::vector<PlacedGlyph>& out) {
    out.clear();

    TextMetrics metrics;
    if (style.font == nullptr || !style.font->ok() || style.pixel_height <= 0.0f) return metrics;

    const FontMetrics font = style.font->metrics(style.pixel_height);
    const float       step = font.line_height * style.line_spacing;
    metrics.first_baseline = font.ascent;

    std::vector<Line> lines;
    lines.push_back({ 0, 0, 0.0f });

    float pen        = 0.0f;   // along the current line, from its left edge
    int   line_index = 0;
    int   previous   = 0;      // previous glyph index, for kerning across it

    // **Layout goes word by word, not letter by letter.** A word is gathered
    // here with each glyph's offset from the word's own start, and only then
    // asked whether it fits. Deciding per letter means discovering halfway
    // through a word that it has to move, and moving it means undoing
    // placements already made — which is where the first version of this
    // function went wrong.
    struct Pending {
        std::uint32_t codepoint = 0;
        int           index     = 0;
        GlyphMetrics  metrics{};
        float         local_pen = 0.0f;
    };
    std::vector<Pending> word;
    float                word_advance = 0.0f;   // including kerning inside the word
    float                word_ink     = 0.0f;   // to the right edge of the last glyph's ink

    const auto finish_line = [&](float width) {
        lines.back().count = out.size() - lines.back().first;
        lines.back().width = width;
        if (width > metrics.width) metrics.width = width;
    };

    const auto start_line = [&] {
        ++line_index;
        lines.push_back({ out.size(), 0, 0.0f });
        pen      = 0.0f;
        previous = 0;
    };

    const auto place = [&](std::uint32_t codepoint, const GlyphMetrics& glyph, float at) {
        const float width  = static_cast<float>(glyph.width());
        const float height = static_cast<float>(glyph.height());

        PlacedGlyph placed;
        placed.codepoint = codepoint;
        placed.size      = { width, height };
        placed.centre    = { at + static_cast<float>(glyph.box_x0) + width * 0.5f,
                             font.ascent + static_cast<float>(line_index) * step
                                 + static_cast<float>(glyph.box_y0) + height * 0.5f };
        placed.line      = line_index;
        out.push_back(placed);
    };

    const auto commit_word = [&] {
        if (word.empty()) return;

        float lead = previous != 0
                       ? style.font->kerning(previous, word.front().index, font.scale)
                       : 0.0f;

        // Wrap if the word's ink would cross the limit — and only if this line
        // already holds something, because a word wider than the whole wrap
        // width has to overflow somewhere and the line it starts is the least
        // surprising place.
        if (style.wrap_width > 0.0f && pen + lead + word_ink > style.wrap_width
            && lines.back().first < out.size()) {
            finish_line(pen);
            start_line();
            lead = 0.0f;   // nothing precedes it now, so nothing kerns against it
        }

        pen += lead;
        for (const Pending& pending : word) {
            place(pending.codepoint, pending.metrics, pen + pending.local_pen);
        }
        pen += word_advance;
        previous = word.back().index;

        word.clear();
        word_advance = 0.0f;
        word_ink     = 0.0f;
    };

    size_t cursor = 0;
    while (cursor < text.size()) {
        const std::uint32_t codepoint = decode_utf8(text, cursor);
        if (codepoint == 0) break;

        if (codepoint == '\r') continue;   // a CRLF file should not draw a box

        if (codepoint == '\n') {
            commit_word();
            finish_line(pen);
            start_line();
            continue;
        }

        const int          index = style.font->glyph_index(codepoint);
        const GlyphMetrics glyph = style.font->glyph_metrics(index, font.scale);

        if (breakable(codepoint)) {
            // A space ends the word before it and then just moves the pen. It
            // never triggers a wrap, which is what stops a trailing space
            // pushing a line down for ink nobody can see.
            commit_word();
            if (previous != 0) pen += style.font->kerning(previous, index, font.scale);
            if (!glyph.blank()) place(codepoint, glyph, pen);
            pen += glyph.advance;
            previous = index;
            continue;
        }

        // Inside a word. Kerning against the glyph before it is part of the
        // word's own width, so it goes in here rather than at commit time.
        if (!word.empty()) {
            word_advance += style.font->kerning(word.back().index, index, font.scale);
        }
        if (!glyph.blank()) word.push_back({ codepoint, index, glyph, word_advance });
        word_ink     = word_advance + static_cast<float>(glyph.box_x1);
        word_advance += glyph.advance;
    }

    commit_word();
    finish_line(pen);

    metrics.lines  = static_cast<int>(lines.size());
    metrics.height = static_cast<float>(metrics.lines - 1) * step + font.line_height;

    // Alignment shifts finished lines sideways. The block is the wrap width if
    // there is one and the widest line otherwise — so centring without a wrap
    // width centres the lines against each other, which is what it looks like
    // it ought to do.
    if (style.align != Align::Left) {
        const float block = style.wrap_width > 0.0f ? style.wrap_width : metrics.width;
        for (const Line& line : lines) {
            // Never negative. A line's width is measured in advances while
            // wrapping is decided on ink, so a line can finish with its pen a
            // shade past the wrap width — and a negative slack would then
            // shove centred text out through the *left* edge of its own box,
            // which is how this was found. A line that does not fit stays
            // flush left and overflows to the right, as it would anywhere else.
            const float slack = d1::max(0.0f, block - line.width);
            const float shift = style.align == Align::Centre ? slack * 0.5f : slack;
            for (size_t i = line.first; i < line.first + line.count && i < out.size(); ++i) {
                out[i].centre.x += shift;
            }
        }
        if (style.wrap_width > 0.0f) metrics.width = block;
    }

    return metrics;
}

TextMetrics measure_text(const TextStyle& style, std::string_view text,
                         std::vector<PlacedGlyph>& scratch) {
    return layout_text(style, text, scratch);
}

TextMetrics measure_text(const TextStyle& style, std::string_view text) {
    std::vector<PlacedGlyph> scratch;
    return layout_text(style, text, scratch);
}

// ----------------------------------------------------------------- drawing

TextMetrics draw_text(SpriteBatch& batch, GlyphAtlas& atlas, const TextStyle& style, Vec2 top_left,
                      std::string_view text, std::vector<PlacedGlyph>& scratch) {
    const TextMetrics metrics = layout_text(style, text, scratch);

    // The one thing layout could not know: where each glyph ended up in the
    // atlas. Asking here is also what rasterises a character the first time it
    // is *drawn* rather than the first time it is measured.
    for (const PlacedGlyph& placed : scratch) {
        const Glyph* glyph = atlas.glyph(*style.font, style.pixel_height, placed.codepoint);
        if (glyph == nullptr) continue;

        batch.draw({ .texture = atlas.texture(),
                     .centre  = { top_left.x + placed.centre.x, top_left.y + placed.centre.y },
                     .size    = placed.size,
                     .uv_rect = glyph->uv,
                     .colour  = style.colour,
                     .layer   = style.layer });
    }
    return metrics;
}

TextMetrics draw_text(SpriteBatch& batch, GlyphAtlas& atlas, const TextStyle& style, Vec2 top_left,
                      std::string_view text) {
    std::vector<PlacedGlyph> scratch;
    return draw_text(batch, atlas, style, top_left, text, scratch);
}

}  // namespace d1::render2d
