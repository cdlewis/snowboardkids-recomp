#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sk1::ui_assets {
struct FontGlyph {
    uint32_t codepoint = 0;
    int x = 0, y = 0, width = 0, height = 0;
    int offset_x = 0, offset_y = 0;
    float advance = 0;
};
struct Font {
    std::string family;
    int strikes = 6;
    int native_size = 16, ascent = 16, descent = 0, line_height = 16;
    int texture_width = 0, texture_height = 0;
    std::vector<uint8_t> rgba;
    std::vector<FontGlyph> glyphs;
    std::vector<uint8_t> opentype;
};
// Bitmap-only sfnt with integer strikes; all multibyte fields are big endian.
std::vector<uint8_t> make_opentype(const Font& font);
}
