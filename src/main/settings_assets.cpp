#include "settings_assets.h"
#include "rom_ui_assets.h"
#include "generated/menu_asset_metadata.h"
#include "recomp_theme.h"
#include "recompui/fonts.h"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "util/file.h"
#include <json/json.hpp>
#include <array>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace {
using Json = nlohmann::json;
namespace fs = std::filesystem;
// Increment to regenerate prepared files after cache or font-generation changes.
constexpr uint32_t kCacheVersion = 1;
constexpr size_t kMaxFontBytes = 16 * 1024 * 1024;
struct ImageSpec {
    const char* name;
    int width, height;
};
constexpr std::array<ImageSpec, 7> kImages{ { { "retro/background.png", 768, 256 },
                                              { "retro/window.png", 40, 40 },
                                              { "retro/button.png", 83, 19 },
                                              { "retro/selected.png", 80, 16 },
                                              { "retro/disabled.png", 83, 19 },
                                              { "retro/handle.png", 11, 10 },
                                              { "retro/press-button.png", 32, 16 } } };
constexpr std::array<const char*, 10> kFonts{ { "Snowboard Settings Narrow", "Snowboard Settings Narrow Selected",
                                                "Snowboard Settings Narrow Blue", "Snowboard Settings Narrow Disabled",
                                                "Snowboard Settings Compact", "Snowboard Settings Compact Selected",
                                                "Snowboard Settings Player 1", "Snowboard Settings Player 2",
                                                "Snowboard Settings Player 3", "Snowboard Settings Player 4" } };
struct PreparedFont {
    std::string family;
    std::vector<uint8_t> bytes;
    uint64_t checksum;
};
struct PreparedAssets {
    std::vector<sk1::ui_assets::Image> images;
    std::vector<PreparedFont> fonts;
    bool from_cache = false;
};
uint64_t checksum(std::span<const uint8_t> bytes) {
    uint64_t result = 14695981039346656037ULL;
    for (uint8_t byte : bytes) {
        result ^= byte;
        result *= 1099511628211ULL;
    }
    return result;
}
std::vector<uint8_t> read_bytes(const fs::path& path, size_t limit) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() < 0 || static_cast<uint64_t>(input.tellg()) > limit)
        throw std::runtime_error("Could not read " + path.filename().string());
    std::vector<uint8_t> bytes(static_cast<size_t>(input.tellg()));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()))
        throw std::runtime_error("Incomplete read of " + path.filename().string());
    return bytes;
}
void write_bytes(const fs::path& path, std::span<const uint8_t> bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    output.close();
    if (!output)
        throw std::runtime_error("Could not write " + path.filename().string());
}
fs::path cache_folder(const recomp::GameEntry& game) {
    std::ostringstream identity;
    identity << std::hex << std::setw(16) << std::setfill('0') << game.rom_hash;
    return recomp::get_config_path() / "ui-assets" / identity.str() / "settings";
}
fs::path image_path(const fs::path& folder, const char* name) {
    return folder / "images" / (fs::path(name).stem().string() + ".rgba");
}
std::vector<uint8_t> read_asset(const fs::path& path, const Json& info, size_t limit) {
    const auto size = info.at("bytes").get<size_t>();
    if (!size || size > limit)
        throw std::runtime_error("Invalid cached asset size");
    auto bytes = read_bytes(path, size);
    if (bytes.size() != size || checksum(bytes) != info.at("checksum").get<uint64_t>())
        throw std::runtime_error("UI cache checksum mismatch");
    return bytes;
}
PreparedAssets read_cache(const recomp::GameEntry& game) {
    const auto folder = cache_folder(game);
    auto manifest = Json::parse(read_bytes(folder / "manifest.json", 64 * 1024));
    if (manifest.at("cache_version") != kCacheVersion ||
        manifest.at("extractor_version") != sk1::ui_assets::kExtractorVersion ||
        manifest.at("rom_hash").get<uint64_t>() != game.rom_hash || manifest.at("images").size() != kImages.size() ||
        manifest.at("fonts").size() != kFonts.size())
        throw std::runtime_error("UI cache version or contents mismatch");
    PreparedAssets result;
    result.from_cache = true;
    for (const auto& spec : kImages) {
        const auto& info = manifest.at("images").at(spec.name);
        const size_t size = size_t(spec.width) * spec.height * 4;
        if (info.at("width") != spec.width || info.at("height") != spec.height || info.at("bytes") != size)
            throw std::runtime_error("Invalid cached UI image dimensions");
        result.images.push_back(
            { spec.name, spec.width, spec.height, read_asset(image_path(folder, spec.name), info, size) });
    }
    for (const auto* family : kFonts) {
        const auto& info = manifest.at("fonts").at(family);
        result.fonts.push_back({ family,
                                 read_asset(folder / "fonts" / (std::string(family) + ".otf"), info, kMaxFontBytes),
                                 info.at("checksum").get<uint64_t>() });
    }
    return result;
}
void write_cache(const recomp::GameEntry& game, const PreparedAssets& assets) {
    const auto folder = cache_folder(game);
    fs::create_directories(folder / "images");
    fs::create_directories(folder / "fonts");
    Json manifest{ { "cache_version", kCacheVersion },
                   { "extractor_version", sk1::ui_assets::kExtractorVersion },
                   { "rom_hash", game.rom_hash },
                   { "images", Json::object() },
                   { "fonts", Json::object() } };
    for (size_t i = 0; i < assets.images.size(); ++i) {
        const auto& image = assets.images[i];
        write_bytes(image_path(folder, kImages[i].name), image.rgba);
        manifest["images"][image.name] = { { "width", image.width },
                                           { "height", image.height },
                                           { "bytes", image.rgba.size() },
                                           { "checksum", checksum(image.rgba) } };
    }
    for (const auto& font : assets.fonts) {
        write_bytes(folder / "fonts" / (font.family + ".otf"), font.bytes);
        manifest["fonts"][font.family] = { { "bytes", font.bytes.size() }, { "checksum", font.checksum } };
    }
    // Publish the manifest last. Interrupted writes are rejected on the next load.
    const auto text = manifest.dump(2);
    const auto temporary = folder / "manifest.json.tmp";
    write_bytes(temporary, { reinterpret_cast<const uint8_t*>(text.data()), text.size() });
    std::error_code ec;
    fs::rename(temporary, folder / "manifest.json", ec);
    if (ec) {
        fs::remove(folder / "manifest.json", ec);
        fs::rename(temporary, folder / "manifest.json");
    }
}
PreparedAssets prepare_assets(const recomp::GameEntry& game, bool use_cache = true) {
    if (use_cache) {
        try {
            return read_cache(game);
        } catch (const std::exception&) { /* Regenerate missing or invalid files from the ROM. */
        }
    }
    auto rom = read_bytes(recomp::get_config_path() / game.stored_filename(), 64 * 1024 * 1024);
    const auto region = game.game_id == u8"snowboardkids.n64.pal" ? sk1::ui_assets::Region::PAL :
                        game.game_id == u8"snowboardkids.n64.jp" ? sk1::ui_assets::Region::Japan : sk1::ui_assets::Region::US;
    auto bundle = sk1::ui_assets::extract(rom, region);
    if (bundle.images.size() != kImages.size() || bundle.fonts.size() != kFonts.size())
        throw std::runtime_error("Incomplete settings assets");
    PreparedAssets result;
    result.images = std::move(bundle.images);
    for (size_t i = 0; i < result.images.size(); ++i) {
        const auto& image = result.images[i];
        const auto& spec = kImages[i];
        if (image.name != spec.name || image.width != spec.width || image.height != spec.height ||
            image.rgba.size() != size_t(spec.width) * spec.height * 4)
            throw std::runtime_error("Invalid prepared UI image");
    }
    for (size_t i = 0; i < bundle.fonts.size(); ++i) {
        auto& font = bundle.fonts[i];
        if (font.family != kFonts[i] || font.opentype.empty() || font.opentype.size() > kMaxFontBytes)
            throw std::runtime_error("Invalid prepared UI font");
        const auto hash = checksum(font.opentype);
        result.fonts.push_back({ std::move(font.family), std::move(font.opentype), hash });
    }
    try {
        write_cache(game, result);
    } catch (const std::exception&) { /* The complete in-memory assets remain usable. */
    }
    return result;
}
// Asset ownership is independent of the selected launch region. Migrate existing
// caches by choosing the oldest valid bundle if no source has been saved yet.
const recomp::GameEntry& asset_source(const recomp::GameEntry& selected,
                                     std::span<const recomp::GameEntry> supported) {
    std::ifstream preference{recomp::get_config_path() / "ui-assets" / "region.txt"};
    std::string saved_id;
    preference >> saved_id;
    const recomp::GameEntry* saved_source = nullptr;
    for (const auto& game : supported) {
        if (saved_id != reinterpret_cast<const char*>(game.game_id.c_str())) continue;
        try { read_cache(game); return game; } catch (const std::exception&) {}
        saved_source = &game;
    }
    const recomp::GameEntry* oldest = nullptr;
    fs::file_time_type oldest_time = fs::file_time_type::max();
    for (const auto& game : supported) {
        try {
            const auto modified = fs::last_write_time(cache_folder(game) / "manifest.json");
            if (modified < oldest_time) {
                read_cache(game);
                oldest = &game;
                oldest_time = modified;
            }
        } catch (const std::exception&) {}
    }
    if (oldest) return *oldest;
    if (saved_source) {
        auto id = saved_source->game_id;
        if (recomp::is_rom_valid(id)) return *saved_source;
    }
    return selected;
}
// Keep different ROM font contents distinct in RmlUi's first-face lookup.
std::string font_prefix(const PreparedAssets& assets) {
    uint64_t hash = 0;
    for (const auto& font : assets.fonts)
        hash ^= font.checksum;
    std::ostringstream prefix;
    prefix << "SK1-" << std::hex << hash << ' ';
    return prefix.str();
}
bool load_fonts(PreparedAssets& assets, const std::string& prefix) {
    for (auto& font : assets.fonts)
        if (!recompui::load_font_from_bytes(prefix + font.family, std::move(font.bytes)))
            return false;
    return true;
}
} // namespace

bool sk1::prepare_settings_assets(const recomp::GameEntry& selected, std::span<const recomp::GameEntry> supported,
                                  std::string& error) {
    recompui::config::set_available(false);
    try {
        const auto& game = asset_source(selected, supported);
        auto bundle = prepare_assets(game);
        auto prefix = font_prefix(bundle);
        if (!load_fonts(bundle, prefix)) {
            if (!bundle.from_cache)
                throw std::runtime_error("Could not load the game's OpenType font");
            bundle = prepare_assets(game, false);
            prefix = font_prefix(bundle);
            if (!load_fonts(bundle, prefix))
                throw std::runtime_error("Could not load the game's OpenType font");
        }
        auto stylesheet = ui_assets::canonical_stylesheet();
        std::ostringstream identity;
        identity << std::hex << game.rom_hash << '/' << kCacheVersion << '-' << ui_assets::kExtractorVersion;
        std::string background_source;
        recompui::Color background_color;
        for (const auto& image : bundle.images) {
            auto unique_name =
                "retro/cache/" + identity.str() + '/' + std::filesystem::path(image.name).filename().string();
            if (image.name == "retro/background.png") {
                background_source = unique_name;
                // (0,0) is an unpatterned background texel in both ROM regions.
                // Keep the clear colour identical to the cropped logo cells.
                background_color = { image.rgba[0], image.rgba[1], image.rgba[2], image.rgba[3] };
            }
            size_t position = 0;
            while ((position = stylesheet.find(image.name, position)) != std::string::npos) {
                stylesheet.replace(position, image.name.size(), unique_name);
                position += unique_name.size();
            }
            std::vector<char> pixels(image.rgba.begin(), image.rgba.end());
            recompui::queue_image_from_bytes_rgba32(unique_name, pixels, image.width, image.height,
                                                    recompui::ImageFilter::Nearest);
        }
        if (!recompui::append_stylesheet(stylesheet))
            throw std::runtime_error("Could not register the game's menu frames");
        std::array<recompui::Color, 4> player_colors;
        for (size_t i = 0; i < player_colors.size(); ++i) {
            const auto& rgba = ui_assets::native::player_colors[i];
            player_colors[i] = { rgba[0], rgba[1], rgba[2], rgba[3] };
        }
        // Static companion artwork is application-owned, like the ROM images.
        for (const char* name : { "checkbox", "checkbox-checked", "scroll-up", "scroll-down", "keycap" }) {
            const std::string source = std::string("retro/") + name + ".png";
            std::ifstream input(recompui::file::get_asset_path(source.c_str()), std::ios::binary);
            if (!input)
                throw std::runtime_error("Could not load menu image: " + source);
            std::vector<char> bytes{ std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
            recompui::queue_image_from_bytes_file(source, bytes, recompui::ImageFilter::Nearest);
        }
        snowboardkids::theme::activate_rom_assets(background_source, background_color, player_colors, prefix);
        recompui::config::set_available(true);
        // Cache failures must not prevent use of the complete in-memory assets.
        std::error_code ec;
        fs::create_directories(recomp::get_config_path() / "ui-assets", ec);
        std::ofstream preference{recomp::get_config_path() / "ui-assets" / "region.txt"};
        preference << reinterpret_cast<const char*>(game.game_id.c_str());
        error.clear();
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}
