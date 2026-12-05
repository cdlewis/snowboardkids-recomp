#include "rom_font.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace sk1::ui_assets {
namespace {
struct Bytes : std::vector<uint8_t> {
    void u8(int v) {
        push_back(uint8_t(v));
    }
    void u16(int v) {
        u8(v >> 8);
        u8(v);
    }
    void u32(uint32_t v) {
        u16(v >> 16);
        u16(v);
    }
    void pad(size_t n) {
        insert(end(), n, 0);
    }
    void append(const std::vector<uint8_t> &b) {
        insert(end(), b.begin(), b.end());
    }
    void patch(size_t pos, uint32_t v) {
        for (int i = 3; i >= 0; --i) {
            at(pos + i) = uint8_t(v);
            v >>= 8;
        }
    }
    uint32_t sum() const {
        uint32_t s = 0;
        for (size_t i = 0; i < size(); i += 4) {
            uint32_t v = 0;
            for (size_t j = 0; j < 4; ++j)
                v = (v << 8) | (i + j < size() ? at(i + j) : 0);
            s += v;
        }
        return s;
    }
};
void line_metrics(Bytes &b, int height, int width) {
    // Larger strikes shift the baseline within the same line box so that the
    // signed-byte bitmap bearings remain representable. Visible pixels do not move.
    const int ascent = std::min(height, 112), descent = height - ascent;
    b.u8(ascent);
    b.u8(-descent);
    b.u8(width);
    b.u8(1);
    b.pad(4);
    b.u8(ascent);
    b.u8(-descent);
    b.pad(2);
}
} // namespace
std::vector<uint8_t> make_opentype(const Font &font) {
    if (font.strikes < 1 || font.strikes > 9 || font.glyphs.empty() ||
        (font.native_size != 8 && font.native_size != 16) ||
        font.rgba.size() != size_t(font.texture_width) * font.texture_height * 4)
        throw std::runtime_error("Invalid ROM font");
    auto glyphs = font.glyphs;
    std::sort(glyphs.begin(), glyphs.end(), [](auto &a, auto &b) {
        return a.codepoint < b.codepoint;
    });
    // Glyph zero is an empty .notdef. Missing Unicode remains a normal RmlUi fallback.
    glyphs.insert(glyphs.begin(), FontGlyph{});
    const int count = int(glyphs.size());
    std::map<std::string, Bytes> tables;
    auto &head = tables["head"];
    head.u32(0x10000);
    head.u32(0x10000);
    head.u32(0);
    head.u32(0x5f0f3cf5);
    head.u16(0);
    head.u16(1024);
    // Fixed valid sfnt timestamps keep the generated files deterministic.
    head.u32(0);
    head.u32(3660681600U);
    head.u32(0);
    head.u32(3660681600U);
    head.u16(0);
    head.u16(0);
    head.u16(1024);
    head.u16(1024);
    head.u16(0);
    head.u16(8);
    head.u16(2);
    head.u16(0);
    head.u16(0);
    auto &hhea = tables["hhea"];
    hhea.u32(0x10000);
    hhea.u16(1024);
    hhea.u16(0);
    hhea.u16(0);
    hhea.u16(1024);
    hhea.u16(0);
    hhea.u16(0);
    hhea.u16(1024);
    hhea.u16(1);
    hhea.u16(0);
    hhea.u16(0);
    hhea.pad(8);
    hhea.u16(0);
    hhea.u16(count);
    auto &hmtx = tables["hmtx"];
    for (auto &g : glyphs) {
        hmtx.u16(int(std::lround(g.advance * 1024 / font.native_size)));
        hmtx.u16(0);
    }
    auto &maxp = tables["maxp"];
    maxp.u32(0x5000);
    maxp.u16(count);
    auto &post = tables["post"];
    post.u32(0x30000);
    post.pad(28);
    auto &os = tables["OS/2"];
    os.u16(4);
    os.u16(512);
    os.u16(400);
    os.u16(5);
    os.u16(0);
    os.pad(22);
    os.pad(10);
    os.pad(16);
    os.u32(0x53424b31);
    os.u16(0x40);
    os.u16(32);
    os.u16(0xffff);
    os.u16(1024);
    os.u16(0);
    os.u16(0);
    os.u16(1024);
    os.u16(0);
    os.pad(8);
    os.u16(1024);
    os.u16(1024);
    os.u16(0);
    os.u16(32);
    os.u16(1);
    auto &name = tables["name"];
    name.u16(0);
    name.u16(4);
    name.u16(54);
    Bytes strings;
    auto postscript_name = font.family;
    postscript_name.erase(std::remove(postscript_name.begin(), postscript_name.end(), ' '), postscript_name.end());
    for (auto [id, value] : std::initializer_list<std::pair<int, std::string>>{
             {1, font.family}, {2, "Regular"}, {4, font.family}, {6, postscript_name}}) {
        name.u16(3);
        name.u16(1);
        name.u16(0x409);
        name.u16(id);
        name.u16(int(value.size() * 2));
        name.u16(int(strings.size()));
        for (unsigned char c : value)
            strings.u16(c);
    }
    name.append(strings);
    auto &cmap = tables["cmap"];
    cmap.u16(0);
    cmap.u16(1);
    cmap.u16(3);
    cmap.u16(10);
    cmap.u32(12);
    cmap.u16(12);
    cmap.u16(0);
    cmap.u32(16 + (count - 1) * 12);
    cmap.u32(0);
    cmap.u32(count - 1);
    for (int i = 1; i < count; ++i) {
        cmap.u32(glyphs[i].codepoint);
        cmap.u32(glyphs[i].codepoint);
        cmap.u32(i);
    }
    auto &data = tables["CBDT"];
    data.u32(0x30000);
    auto &loc = tables["CBLC"];
    loc.u32(0x30000);
    loc.u32(font.strikes);
    const uint32_t index_size = 8 + 8 + 4 * (count + 1);
    for (int scale = 1; scale <= font.strikes; ++scale) {
        loc.u32(8 + font.strikes * 48 + (scale - 1) * index_size);
        loc.u32(index_size);
        loc.u32(1);
        loc.u32(0);
        line_metrics(loc, font.native_size * scale, 8 * scale);
        line_metrics(loc, font.native_size * scale, 8 * scale);
        loc.u16(0);
        loc.u16(count - 1);
        loc.u8(font.native_size * scale);
        loc.u8(font.native_size * scale);
        loc.u8(32);
        loc.u8(1);
    }
    for (int scale = 1; scale <= font.strikes; ++scale) {
        loc.u16(0);
        loc.u16(count - 1);
        loc.u32(8); // One format-1 index subtable per strike.
        loc.u16(1);
        loc.u16(1);
        loc.u32(uint32_t(data.size()));
        const auto start = data.size();
        const int baseline_shift = std::max(0, font.native_size * scale - 112);
        for (auto &g : glyphs) {
            loc.u32(uint32_t(data.size() - start));
            if (g.x < 0 || g.y < 0 || g.width < 0 || g.height < 0 || g.x + g.width > font.texture_width ||
                g.y + g.height > font.texture_height || !std::isfinite(g.advance) || g.advance < 0 ||
                g.width * scale > 255 || g.height * scale > 255 || std::abs(g.offset_x * scale) > 127 ||
                std::abs(-g.offset_y * scale - baseline_shift) > 127 || g.advance * scale > 255)
                throw std::runtime_error("ROM glyph does not fit OpenType bitmap metrics");
            data.u8(g.height * scale);
            data.u8(g.width * scale);
            data.u8(g.offset_x * scale);
            data.u8(-g.offset_y * scale - baseline_shift);
            data.u8(int(std::lround(g.advance * scale)));
            for (int y = 0; y < g.height * scale; ++y)
                for (int x = 0; x < g.width * scale; ++x) {
                    const auto p = (size_t(g.y + y / scale) * font.texture_width + g.x + x / scale) * 4;
                    const auto a = font.rgba[p + 3];
                    for (int c : {2, 1, 0})
                        data.u8((font.rgba[p + c] * a + 127) / 255);
                    data.u8(a);
                }
        }
        loc.u32(uint32_t(data.size() - start));
    }
    Bytes output;
    output.u32(0x10000);
    output.u16(int(tables.size()));
    output.u16(128);
    output.u16(3);
    output.u16(int(tables.size() * 16 - 128));
    const size_t directory = output.size();
    output.pad(tables.size() * 16);
    size_t index = 0, head_offset = 0;
    for (auto &[tag, table] : tables) {
        const auto pos = directory + index++ * 16;
        for (int i = 0; i < 4; ++i)
            output[pos + i] = tag[i];
        output.patch(pos + 4, table.sum());
        output.patch(pos + 8, uint32_t(output.size()));
        output.patch(pos + 12, uint32_t(table.size()));
        if (tag == "head")
            head_offset = output.size();
        output.append(table);
        while (output.size() % 4)
            output.u8(0);
    }
    output.patch(head_offset + 8, 0xb1b0afba - output.sum());
    return output;
}
} // namespace sk1::ui_assets
