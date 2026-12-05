#pragma once

#include "librecomp/game.hpp"
#include <string>

namespace sk1 {
// UI-thread operation. Reads the already-validated stored ROM, prepares its
// native UI bundle, and enables settings only after publication succeeds.
bool prepare_settings_assets(const recomp::GameEntry& game, std::string& error);
}
