#pragma once

#include "librecomp/game.hpp"
#include <string>
#include <span>

namespace sk1 {
// UI-thread operation. Reuses the first prepared region's bundle across launches,
// generating from a validated ROM only when no usable bundle remains.
bool prepare_settings_assets(const recomp::GameEntry& game, std::span<const recomp::GameEntry> supported, std::string& error);
}
