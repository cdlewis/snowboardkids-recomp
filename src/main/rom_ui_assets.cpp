#include "rom_ui_assets.h"
#include "generated/menu_asset_metadata.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

namespace sk1::ui_assets {
namespace {
using Bytes = std::span<const uint8_t>;
[[noreturn]] void bad(const std::string &message) {
    throw std::runtime_error("ROM menu assets: " + message);
}
void range(Bytes bytes, size_t offset, size_t count) {
    if (offset > bytes.size() || count > bytes.size() - offset)
        bad("truncated asset range");
}
uint16_t u16(Bytes bytes, size_t offset) {
    range(bytes, offset, 2);
    return (uint16_t(bytes[offset]) << 8) | bytes[offset + 1];
}
uint32_t u32(Bytes bytes, size_t offset) {
    range(bytes, offset, 4);
    return (uint32_t(u16(bytes, offset)) << 16) | u16(bytes, offset + 2);
}
struct Node {
    uint32_t weight;
    int left = -1, right = -1, value = -1;
};
std::vector<uint8_t> decompress(Bytes bytes) {
    range(bytes, 0, 6);
    const size_t output_size = u32(bytes, 0);
    if (!output_size || output_size > 4 * 1024 * 1024 || bytes[4] > 1)
        bad("invalid compressed header");
    std::vector<Node> nodes;
    std::vector<int> queue;
    std::array<bool, 256> seen{};
    auto insert = [&](int index) {
        auto it = queue.begin();
        while (it != queue.end() && nodes[*it].weight >= nodes[index].weight)
            ++it;
        queue.insert(it, index);
    };
    size_t cursor = 5;
    bool first = true;
    for (;;) {
        range(bytes, cursor, 1);
        const unsigned begin = bytes[cursor++];
        if (!first && begin == 0)
            break;
        first = false;
        range(bytes, cursor, 1);
        const unsigned end = bytes[cursor++];
        if (end < begin)
            bad("invalid Huffman symbol range");
        for (unsigned value = begin; value <= end; ++value) {
            range(bytes, cursor, 1);
            if (seen[value])
                bad("duplicate Huffman symbol");
            seen[value] = true;
            nodes.push_back(Node{bytes[cursor++], -1, -1, int(value)});
            insert(int(nodes.size() - 1));
        }
    }
    if (queue.empty())
        bad("empty Huffman table");
    while (queue.size() > 1) {
        const int right = queue.back();
        queue.pop_back();
        const int left = queue.back();
        queue.pop_back();
        nodes.push_back(Node{nodes[left].weight + nodes[right].weight, left, right, -1});
        insert(int(nodes.size() - 1));
    }
    size_t bit = 0;
    auto symbol = [&]() {
        int node = queue.front();
        while (nodes[node].value < 0) {
            range(bytes, cursor + bit / 8, 1);
            const bool value = (bytes[cursor + bit / 8] >> (7 - bit % 8)) & 1;
            ++bit;
            node = value ? nodes[node].right : nodes[node].left;
        }
        return uint8_t(nodes[node].value);
    };
    std::vector<uint8_t> output;
    output.reserve(output_size);
    while (output.size() < output_size) {
        const unsigned a = symbol();
        if (!bytes[4]) {
            output.push_back(uint8_t(a));
            continue;
        }
        const unsigned b = symbol();
        if (!a) {
            output.push_back(uint8_t(b));
            continue;
        }
        const size_t count = a >> 4, back = ((a << 8) | b) & 0xfff;
        if (!count || !back || back > output.size() || count > output_size - output.size())
            bad("invalid Huffman/LZ copy");
        for (size_t i = 0; i < count; ++i)
            output.push_back(output[output.size() - back]);
    }
    return output;
}
std::array<uint8_t, 4> rgba16(uint16_t value) {
    return {uint8_t(((value >> 11) & 31) * 255 / 31), uint8_t(((value >> 6) & 31) * 255 / 31),
            uint8_t(((value >> 1) & 31) * 255 / 31), uint8_t((value & 1) ? 255 : 0)};
}
Image empty_image(std::string name, int width, int height) {
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096)
        bad("invalid image dimensions");
    return {std::move(name), width, height, std::vector<uint8_t>(size_t(width) * height * 4)};
}
void pixel(Image &image, int x, int y, const std::array<uint8_t, 4> &value) {
    if (x < 0 || y < 0 || x >= image.width || y >= image.height)
        bad("invalid image write");
    std::copy(value.begin(), value.end(), image.rgba.begin() + (size_t(y) * image.width + x) * 4);
}
void blit(Image &target, const Image &source, int x, int y) {
    if (x < 0 || y < 0 || x + source.width > target.width || y + source.height > target.height)
        bad("invalid atlas bounds");
    for (int row = 0; row < source.height; ++row)
        std::copy_n(source.rgba.begin() + size_t(row) * source.width * 4, source.width * 4,
                    target.rgba.begin() + (size_t(row + y) * target.width + x) * 4);
}
void fill(Image &image, int x, int y, int width, int height, std::array<uint8_t, 4> color) {
    for (int row = y; row < y + height; ++row)
        for (int col = x; col < x + width; ++col)
            pixel(image, col, row, color);
}
struct Bank {
    std::vector<uint8_t> bytes;
    size_t entries = 0, palette_base = 0;
    explicit Bank(std::vector<uint8_t> data) : bytes(std::move(data)) {
        entries = u32(bytes, 4);
        if (!entries || entries > 4096)
            bad("invalid sprite count");
        palette_base = 8 + entries * 8;
        range(bytes, 0, palette_base);
    }
    Image sprite(size_t index, int palette = -1) const {
        if (index >= entries)
            bad("sprite index exceeds bank");
        const size_t entry = 8 + index * 8, image_offset = u32(bytes, entry);
        const int width = bytes[entry + 6], height = bytes[entry + 7];
        if (palette < 0)
            palette = u16(bytes, entry + 4);
        const size_t palette_offset = palette_base + size_t(palette) * 32;
        if (palette_offset + 32 > image_offset)
            bad("sprite palette overlaps image");
        range(bytes, palette_offset, 32);
        range(bytes, image_offset, (size_t(width) * height + 1) / 2);
        auto image = empty_image({}, width, height);
        for (size_t i = 0; i < size_t(width) * height; ++i) {
            const uint8_t packed = bytes[image_offset + i / 2];
            const unsigned nibble = (i & 1) ? packed & 15 : packed >> 4;
            const auto color = rgba16(u16(bytes, palette_offset + nibble * 2));
            std::copy(color.begin(), color.end(), image.rgba.begin() + i * 4);
        }
        return image;
    }
};
std::vector<uint8_t> decode_bank(Bytes rom, size_t start, size_t end) {
    if (start >= end)
        bad("invalid bank range");
    range(rom, start, end - start);
    return decompress(rom.subspan(start, end - start));
}
Image background(Bytes bytes) {
    range(bytes, 0, 16);
    const int gw = u16(bytes, 0), gh = u16(bytes, 2), tw = u16(bytes, 4), th = u16(bytes, 6);
    const size_t count = u16(bytes, 8), map_start = u16(bytes, 10), palettes = u16(bytes, 12), images = u16(bytes, 14);
    if (!gw || !gh || !tw || !th || gw > 128 || gh > 128 || tw > 128 || th > 128 || !count ||
        16 + count * 4 > map_start || map_start + size_t(gw) * gh * 2 > palettes || palettes > images ||
        (images - palettes) % 32)
        bad("invalid background tilemap");
    range(bytes, images, 0);
    auto out = empty_image("retro/background.png", gw * tw, gh * th);
    const size_t image_size = (size_t(tw) * th + 1) / 2;
    for (int cell = 0; cell < gw * gh; ++cell) {
        const size_t tile = u16(bytes, map_start + size_t(cell) * 2);
        if (!tile)
            continue;
        if (tile >= count)
            bad("invalid background tile index");
        const size_t table = 16 + tile * 4, image_index = u16(bytes, table);
        const unsigned palette_index = bytes[table + 2], flip = bytes[table + 3];
        if (!image_index || palettes + (palette_index + 1) * 32 > images)
            bad("invalid background tile reference");
        const size_t image_start = images + (image_index - 1) * image_size;
        range(bytes, image_start, image_size);
        for (int y = 0; y < th; ++y)
            for (int x = 0; x < tw; ++x) {
                const int sx = (flip & 1) ? tw - 1 - x : x, sy = (flip & 2) ? th - 1 - y : y;
                const size_t i = size_t(sy) * tw + sx;
                const unsigned packed = bytes[image_start + i / 2], nibble = (i & 1) ? packed & 15 : packed >> 4;
                pixel(out, (cell % gw) * tw + x, (cell / gw) * th + y,
                      rgba16(u16(bytes, palettes + palette_index * 32 + nibble * 2)));
            }
    }
    return out;
}
Image frame(const Bank &course) {
    // Exact course preview assembly: 16px left/top, 8px right/bottom and
    // 16px repeating edge tiles. See drawCharacterSelectCoursePreviewFrame.
    auto image = empty_image("retro/window.png", 40, 40);
    fill(image, 4, 4, 32, 32, {0, 0, 0, 255});
    const std::array<std::array<int, 3>, 8> pieces{{{native::COURSE_PREVIEW_FRAME_TOP_LEFT, 0, 0},
                                                    {native::COURSE_PREVIEW_FRAME_TOP, 16, 0},
                                                    {native::COURSE_PREVIEW_FRAME_TOP_RIGHT, 32, 0},
                                                    {native::COURSE_PREVIEW_FRAME_LEFT, 0, 16},
                                                    {native::COURSE_PREVIEW_FRAME_RIGHT, 32, 16},
                                                    {native::COURSE_PREVIEW_FRAME_BOTTOM_LEFT, 0, 32},
                                                    {native::COURSE_PREVIEW_FRAME_BOTTOM, 16, 32},
                                                    {native::COURSE_PREVIEW_FRAME_BOTTOM_RIGHT, 32, 32}}};
    // Transparent source texels must leave the solid window interior behind.
    for (const auto &part : pieces) {
        const auto source = course.sprite(part[0]);
        for (int y = 0; y < source.height; ++y)
            for (int x = 0; x < source.width; ++x) {
                const size_t from = (size_t(y) * source.width + x) * 4;
                if (source.rgba[from + 3])
                    pixel(image, part[1] + x, part[2] + y,
                          {source.rgba[from], source.rgba[from + 1], source.rgba[from + 2], source.rgba[from + 3]});
            }
    }
    return image;
}
void back_menu_interior(Image &image, bool cover_inner_shadow = false) {
    // Follow the centre-connected interior. A rectangular inset can
    // leave slivers between the black backing and an irregular native outline.
    std::vector<std::pair<int, int>> interior{{image.width / 2, image.height / 2}};
    while (!interior.empty()) {
        const auto [x, y] = interior.back();
        interior.pop_back();
        if (x < 0 || y < 0 || x >= image.width || y >= image.height)
            bad("menu outline is not closed");
        const size_t offset = (size_t(y) * image.width + x) * 4;
        // The training button has a one-pixel blue drop shadow. Its top/left
        // portion falls inside the white outline and reads as a gap against
        // the frontend's black interior. Cover only the reachable inner part;
        // the white outline still stops the fill before the outer shadow.
        const bool inner_shadow = cover_inner_shadow && image.rgba[offset] == 0 && image.rgba[offset + 1] == 49 &&
                                  image.rgba[offset + 2] == 131 && image.rgba[offset + 3] == 255;
        if (image.rgba[offset + 3] != 0 && !inner_shadow)
            continue;
        if (x == 0 || y == 0 || x == image.width - 1 || y == image.height - 1)
            bad("menu outline leaks into exterior transparency");
        pixel(image, x, y, {0, 0, 0, 255});
        interior.emplace_back(x - 1, y);
        interior.emplace_back(x + 1, y);
        interior.emplace_back(x, y - 1);
        interior.emplace_back(x, y + 1);
    }
}
Image crop_button(const Image &source, std::string name, int left, int top, int width, int height) {
    auto image = empty_image(std::move(name), width, height);
    range(source.rgba, 0, size_t(source.width) * source.height * 4);
    if (left < 0 || top < 0 || left + width > source.width || top + height > source.height)
        bad("invalid button crop");
    for (int y = 0; y < height; ++y)
        std::copy_n(source.rgba.begin() + (size_t(top + y) * source.width + left) * 4, width * 4,
                    image.rgba.begin() + size_t(y) * width * 4);
    back_menu_interior(image, true);
    return image;
}
std::vector<std::pair<uint32_t, unsigned>> characters() {
    std::vector<std::pair<uint32_t, unsigned>> out;
    for (const auto &glyph : native::glyphs)
        out.emplace_back(glyph.codepoint, glyph.index);
    return out;
}
Font narrow_font(const Bank &bank, int palette, std::string family) {
    constexpr int columns = 16, rows = 4;
    constexpr int width = 8;
    auto atlas = empty_image({}, columns * width, rows * 16);
    auto mapping = characters();
    Font out;
    out.family = std::move(family);
    out.native_size = 16;
    out.ascent = 16;
    out.descent = 0;
    out.line_height = 16;
    out.texture_width = atlas.width;
    out.texture_height = atlas.height;
    for (size_t i = 0; i < mapping.size(); ++i) {
        const auto glyph = bank.sprite(mapping[i].second, palette);
        if (glyph.width != width || glyph.height != 16)
            bad("unexpected native glyph dimensions");
        const int x = int(i % columns) * width, y = int(i / columns) * 16;
        blit(atlas, glyph, x, y);
        out.glyphs.push_back({mapping[i].first, x, y, width, 16, 0, -16, float(width)});
    }
    // Space is a native script control with the same fixed advance and no ink.
    out.glyphs.push_back({' ', 0, rows * 16 - 1, 0, 0, 0, -16, float(width)});
    out.rgba = std::move(atlas.rgba);
    return out;
}
void sheet(std::string &css, const Image &image, const std::string &sprite, int x, int y, int width, int height) {
    css += "@spritesheet native-" + sprite + " {\n src: " + image.name + ";\n " + sprite + ": 0px 0px " +
           std::to_string(image.width) + "px " + std::to_string(image.height) + "px;\n " + sprite +
           "-inner: " + std::to_string(x) + "px " + std::to_string(y) + "px " + std::to_string(width) + "px " +
           std::to_string(height) + "px;\n}\n";
}
} // namespace

std::string canonical_stylesheet() {
    std::string css = "@spritesheet native-retro-background {\n src: retro/background.png;\n retro-background: 0px 0px "
                      "768px 256px;\n retro-background-logo: 0px 64px 96px 64px;\n}\n";
    sheet(css, {"retro/window.png", 40, 40, {}}, "retro-window", 16, 16, 16, 16);
    sheet(css, {"retro/button.png", 83, 19, {}}, "retro-button", 6, 6, 71, 7);
    sheet(css, {"retro/selected.png", 80, 16, {}}, "retro-selected", 6, 6, 68, 4);
    sheet(css, {"retro/disabled.png", 83, 19, {}}, "retro-disabled", 6, 6, 71, 7);
    css += "@spritesheet native-retro-handle {\n src: retro/handle.png;\n retro-handle: 0px 0px 11px 10px;\n}\n";
    css += "@spritesheet native-retro-press-button {\n src: retro/press-button.png;\n retro-press-button-0: 0px 0px "
           "16px 16px;\n retro-press-button-1: 16px 0px 16px 16px;\n}\n";
    return css;
}

Bundle extract(std::span<const uint8_t> rom, Region region) {
    if (rom.size() != 0x800000 || u32(rom, 0) != 0x80371240)
        bad("expected a normalized 8MiB ROM");
    if (rom[0x3e] != (region == Region::Japan ? 'J' : region == Region::PAL ? 'P' : 'E'))
        bad("ROM region does not match selected game");
    const auto &offsets = region == Region::Japan ? native::jp : region == Region::PAL ? native::pal : native::us;
    Bank narrow(decode_bank(rom, offsets.narrow.start, offsets.narrow.end));
    Bank controls(decode_bank(rom, offsets.controls.start, offsets.controls.end));
    Bank course(decode_bank(rom, offsets.course.start, offsets.course.end));
    Bank main(decode_bank(rom, offsets.main.start, offsets.main.end));
    Bundle out;
    out.stylesheet = canonical_stylesheet();
    out.images.push_back(background(decode_bank(rom, offsets.background.start, offsets.background.end)));
    out.images.push_back(frame(course));
    // Real blank white training button and real yellow selection outline. Only
    // transparent exterior padding is trimmed; no corner pixels are redrawn.
    out.images.push_back(
        crop_button(main.sprite(native::MAIN_MENU_BLANK_BUTTON_OUTLINE), "retro/button.png", 3, 3, 83, 19));
    auto selected = controls.sprite(native::MENU_SELECTION_OUTLINE);
    selected.name = "retro/selected.png";
    // The original cursor overlays an existing black menu. Give only its
    // transparent interior that same backing when it is used on the launcher.
    back_menu_interior(selected);
    out.images.push_back(std::move(selected));
    auto disabled = out.images[out.images.size() - 2];
    disabled.name = "retro/disabled.png";
    for (size_t i = 0; i < disabled.rgba.size(); i += 4) {
        const auto value = uint8_t((unsigned(disabled.rgba[i]) + disabled.rgba[i + 1] + disabled.rgba[i + 2]) / 6);
        disabled.rgba[i] = disabled.rgba[i + 1] = disabled.rgba[i + 2] = value;
    }
    out.images.push_back(std::move(disabled));
    // The menu bank's gold star, retaining every opaque texel. Only its
    // transparent right/bottom padding is removed to center it on the value.
    const auto star = controls.sprite(native::MENU_GOLD_STAR);
    if (star.width != 16 || star.height != 16)
        bad("unexpected menu star dimensions");
    auto handle = empty_image("retro/handle.png", 11, 10);
    for (int y = 0; y < star.height; ++y) {
        for (int x = 0; x < star.width; ++x) {
            const size_t offset = (size_t(y) * star.width + x) * 4;
            if (x < handle.width && y < handle.height)
                std::copy_n(star.rgba.begin() + offset, 4, handle.rgba.begin() + (size_t(y) * handle.width + x) * 4);
            else if (star.rgba[offset + 3])
                bad("menu star exceeds transparent crop");
        }
    }
    out.images.push_back(std::move(handle));
    auto press_button = empty_image("retro/press-button.png", 32, 16);
    for (int i = 0; i < 2; ++i) {
        const auto source = controls.sprite(5 + i);
        if (source.width != 16 || source.height != 16)
            bad("unexpected press-button frame dimensions");
        blit(press_button, source, i * 16, 0);
    }
    out.images.push_back(std::move(press_button));
    for (auto [palette, suffix] :
         std::initializer_list<std::pair<int, const char *>>{{0, ""}, {3, " Selected"}, {7, " Blue"}})
        out.fonts.push_back(narrow_font(narrow, palette, std::string("Snowboard Settings Narrow") + suffix));
    out.fonts.push_back(narrow_font(narrow, 8, "Snowboard Settings Narrow Disabled"));
    const Bank ascii(decode_bank(rom, offsets.ascii.start, offsets.ascii.end));
    // Small copy uses the same 8x8 ASCII alphabet as the game's money counter.
    for (auto [palette, suffix] : std::initializer_list<std::pair<int, const char *>>{{0, ""}, {3, " Selected"}}) {
        const auto sheet = ascii.sprite(native::MENU_ASCII_FONT_ATLAS, palette);
        if (sheet.width != 64 || sheet.height != 64)
            bad("unexpected ASCII font atlas");
        Font compact;
        compact.family = std::string("Snowboard Settings Compact") + suffix;
        compact.native_size = compact.ascent = compact.line_height = 8;
        compact.descent = 0;
        compact.texture_width = compact.texture_height = 64;
        compact.rgba = sheet.rgba;
        for (uint32_t c = 0x20; c <= 0x5f; ++c) {
            const auto tile = c - 0x20;
            compact.glyphs.push_back(
                {c, int(tile % 8) * 8, int(tile / 8) * 8, c == ' ' ? 0 : 8, c == ' ' ? 0 : 8, 0, -8, 8});
        }
        out.fonts.push_back(std::move(compact));
    }
    // Match the narrow menu alphabet's 8x16 aspect ratio. Reuse the ASCII %
    // with integer vertical enlargement, keeping the same width as one digit.
    for (auto [font_index, palette] : {std::pair{0, 0}, std::pair{1, 3}}) {
        const auto ascii_sheet = ascii.sprite(native::MENU_ASCII_FONT_ATLAS, palette);
        auto &value_font = out.fonts[font_index];
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 8; ++x) {
                const size_t from = (size_t(y / 2) * ascii_sheet.width + 40 + x) * 4;
                const size_t to = (size_t(48 + y) * value_font.texture_width + x) * 4;
                std::copy_n(ascii_sheet.rgba.begin() + from, 4, value_font.rgba.begin() + to);
                if (!ascii_sheet.rgba[from] && !ascii_sheet.rgba[from + 1] && !ascii_sheet.rgba[from + 2])
                    value_font.rgba[to + 3] = 0;
            }
        value_font.glyphs.push_back({'%', 0, 48, 8, 16, 0, -15, 8});
    }
    // Tint four font faces with the game's player colours.
    for (size_t player = 0; player < native::player_colors.size(); ++player) {
        auto face = out.fonts.front();
        face.family = "Snowboard Settings Player " + std::to_string(player + 1);
        for (size_t p = 0; p < face.rgba.size(); p += 4)
            for (size_t c = 0; c < 3; ++c)
                face.rgba[p + c] = uint8_t((unsigned(face.rgba[p + c]) * native::player_colors[player][c] + 127) / 255);
        out.fonts.push_back(std::move(face));
    }
    for (auto &face : out.fonts) {
        if (face.family == "Snowboard Settings Narrow" || face.family == "Snowboard Settings Narrow Selected" ||
            face.family == "Snowboard Settings Narrow Blue" || face.family.starts_with("Snowboard Settings Compact"))
            face.strikes = 9;
        face.opentype = make_opentype(face);
    }
    out.provenance = {
        {"extractor_version", kExtractorVersion},
        {"region", region == Region::Japan ? "jp" : region == Region::PAL ? "pal" : "us"},
        {"narrow_font",
         {{"rom_offset", offsets.narrow.start}, {"glyph_size", {8, 16}}, {"advance", 8}, {"line_height", 16}}},
        {"font_palettes", {{"normal", 0}, {"selected", 3}, {"blue", 7}}},
        {"percentage_symbol",
         {{"rom_offset", offsets.ascii.start},
          {"sprite", 0},
          {"palettes", {0, 3}},
          {"crop", {40, 0, 8, 8}},
          {"cell", {8, 16}},
          {"scale", {1, 2}},
          {"adaptation", "black background made transparent; original coloured texels enlarged vertically 2x to match "
                         "narrow digit proportions"}}},
        {"compact_font",
         {{"rom_offset", offsets.ascii.start},
          {"sprite", 0},
          {"palettes", {0, 3}},
          {"glyph_size", {8, 8}},
          {"advance", 8}}},
        {"font_mapping", "lib/sk1-decomp/tools/charmap.txt; ASCII digits, capitals and verified punctuation; "
                         "unsupported glyphs use fallback"},
        {"window",
         {{"rom_offset", offsets.course.start},
          {"sprite_indices", {51, 52, 53, 54, 55, 56, 57, 58}},
          {"native_corner_insets", {16, 16, 8, 8}},
          {"assembly", "16px edge repetition; transparent interior filled black"}}},
        {"button",
         {{"rom_offset", offsets.main.start},
          {"sprite", 10},
          {"crop", {3, 3, 83, 19}},
          {"interior", "black backing covers inward blue shadow; native white outline and outer shadow retained"}}},
        {"selected",
         {{"rom_offset", offsets.controls.start},
          {"sprite", 18},
          {"interior", "transparent interior receives black backing"}}},
        {"press_button",
         {{"rom_offset", offsets.controls.start},
          {"sprites", {5, 6}},
          {"frame_size", {16, 16}},
          {"ticks_per_frame", 8},
          {"ticks_per_second", 30}}},
        {"slider_handle",
         {{"rom_offset", offsets.controls.start},
          {"sprite", 37},
          {"crop", {0, 0, 11, 10}},
          {"pixels", "original gold star; transparent padding removed only"}}},
        {"background",
         {{"rom_offset", offsets.background.start}, {"format", "original CI4 tilemap including native flip flags"}}},
        {"adaptations",
         {"solid black content backing", "selected outline transparent interior receives black backing",
          "disabled button dims native white outline; no new border geometry",
          "frontend-only controls are separate from extracted native assets"}}};
    return out;
}
} // namespace sk1::ui_assets
