#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <json/json.hpp>
#include "rom_font.h"

namespace sk1::ui_assets {

inline constexpr uint32_t kExtractorVersion = 10;

struct Image {
    std::string name;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

struct Bundle {
    std::vector<Image> images;
    std::vector<Font> fonts;
    std::string stylesheet;
    nlohmann::json provenance;
};

// Canonical declarations for versioned extractor geometry. Cache consumers must not
// execute arbitrary stylesheet text from a serialized bundle.
std::string canonical_stylesheet();

// Input is the validated, normalized big-endian ROM. Decoding never starts the
// game or modifies its global ROM buffer. Throws std::runtime_error on malformed
// headers, references, palettes, dimensions or compressed streams.
enum class Region { US, Japan, PAL };
Bundle extract(std::span<const uint8_t> normalized_rom, Region region);

} // namespace sk1::ui_assets
