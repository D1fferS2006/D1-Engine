#include "d1/render2d/font.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

#include "stb/stb_truetype.h"

#include <optional>

namespace d1::render2d {

// The one place stb_truetype's types appear. Held by pointer from the header so
// that nothing including font.h also gets 5,000 lines of font parser.
struct Font::Info {
    stbtt_fontinfo font{};
    bool           ready = false;
};

Font::Font() : info_(std::make_unique<Info>()) {}
Font::~Font() = default;

Font::Font(Font&&) noexcept            = default;
Font& Font::operator=(Font&&) noexcept = default;

Font Font::from_file(const std::filesystem::path& path) {
    Font font;

    const std::optional<std::vector<std::byte>> bytes = read_binary_file(path);
    if (!bytes.has_value() || bytes->empty()) {
        log_error("font: {} could not be read, or is empty", asset_label(path));
        return font;
    }

    font = from_memory(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size());
    if (!font.ok()) log_error("font: {} is not a font stb_truetype recognises", asset_label(path));
    return font;
}

Font Font::from_memory(const std::uint8_t* data, size_t bytes) {
    Font font;
    if (data == nullptr || bytes == 0) return font;

    // Copied rather than borrowed: stb_truetype reads from these bytes for as
    // long as the font is alive, so a caller's buffer going out of scope would
    // be a use-after-free with nothing to point at.
    font.data_.assign(data, data + bytes);

    const int offset = stbtt_GetFontOffsetForIndex(font.data_.data(), 0);
    if (offset < 0) return font;

    font.info_->ready = stbtt_InitFont(&font.info_->font, font.data_.data(), offset) != 0;
    return font;
}

bool Font::ok() const { return info_ != nullptr && info_->ready; }

int Font::font_count() const {
    if (!ok()) return 0;
    return stbtt_GetNumberOfFonts(data_.data());
}

FontMetrics Font::metrics(float pixel_height) const {
    FontMetrics out;
    if (!ok() || pixel_height <= 0.0f) return out;

    // Defined so that ascent - descent comes to exactly pixel_height. Checked
    // against the font rather than assumed, because the other plausible
    // meaning — the em size — is larger by the line gap, and every line of
    // text would sit slightly too close to the last.
    out.scale = stbtt_ScaleForPixelHeight(&info_->font, pixel_height);

    int ascent   = 0;
    int descent  = 0;
    int line_gap = 0;
    stbtt_GetFontVMetrics(&info_->font, &ascent, &descent, &line_gap);

    out.ascent   = static_cast<float>(ascent) * out.scale;
    out.descent  = static_cast<float>(descent) * out.scale;   // negative
    out.line_gap = static_cast<float>(line_gap) * out.scale;

    // Many fonts, DroidSans among them, declare a line gap of zero — so this
    // is exactly the pixel height and consecutive lines touch. Leading is the
    // caller's business: see TextStyle::line_spacing.
    out.line_height = out.ascent - out.descent + out.line_gap;
    return out;
}

int Font::glyph_index(std::uint32_t codepoint) const {
    if (!ok()) return 0;
    return stbtt_FindGlyphIndex(&info_->font, static_cast<int>(codepoint));
}

GlyphMetrics Font::glyph_metrics(int glyph, float scale) const {
    GlyphMetrics out;
    if (!ok() || scale <= 0.0f) return out;

    int advance = 0;
    int bearing = 0;
    stbtt_GetGlyphHMetrics(&info_->font, glyph, &advance, &bearing);
    out.advance = static_cast<float>(advance) * scale;

    stbtt_GetGlyphBitmapBox(&info_->font, glyph, scale, scale, &out.box_x0, &out.box_y0,
                            &out.box_x1, &out.box_y1);
    return out;
}

float Font::kerning(int first, int second, float scale) const {
    if (!ok()) return 0.0f;
    return static_cast<float>(stbtt_GetGlyphKernAdvance(&info_->font, first, second)) * scale;
}

void Font::rasterise(int glyph, float scale, std::uint8_t* out, int width, int height,
                     int stride) const {
    if (!ok() || out == nullptr || width <= 0 || height <= 0) return;
    stbtt_MakeGlyphBitmap(&info_->font, out, width, height, stride, scale, scale, glyph);
}

}  // namespace d1::render2d
