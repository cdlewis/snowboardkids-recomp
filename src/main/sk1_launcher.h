#pragma once
#include <span>

namespace recomp {
struct GameEntry;
}

namespace recomp::config { class Config; }

namespace sk1::launcher {

void add_region_setting(recomp::config::Config& config);

void register_callbacks(std::span<const recomp::GameEntry> games);

} // namespace sk1::launcher
