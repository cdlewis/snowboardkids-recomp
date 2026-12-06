#include "zelda_config.h"
#include "../main/sk1_launcher.h"
#include "zelda_sound.h"

#include "recompinput/input_mapping.h"
#include "recompinput/input_types.h"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "util/file.h"

#include <filesystem>
#include <utility>

namespace {
constexpr const char* invert_y_axis_mode_option = "invert_y_axis_mode";
constexpr const char* analog_camera_invert_mode_option = "analog_camera_invert_mode";
constexpr const char* skip_launcher_option = "skip_launcher";
constexpr const char* two_player_split_screen_direction_option = "two_player_split_screen_direction";

enum class TwoPlayerSplitScreenDirection : uint32_t {
    Horizontal,
    Vertical,
};

const std::vector<recomp::config::ConfigOptionEnumOption> two_player_split_screen_direction_options = {
    {TwoPlayerSplitScreenDirection::Horizontal, "Horizontal"},
    {TwoPlayerSplitScreenDirection::Vertical, "Vertical"},
};

constexpr const char* bgm_volume_option = "bgm_volume";
constexpr const char* sfx_volume_option = "sfx_volume";
constexpr const char* voice_volume_option = "voice_volume";

template <typename T = uint32_t>
T get_general_enum_or_default(const std::string& option_id, T default_value) {
    auto& config = recompui::config::get_general_config();
    if (!config.has_option(option_id)) {
        return default_value;
    }

    return static_cast<T>(std::get<uint32_t>(config.get_option_value(option_id)));
}

template <typename T = uint32_t>
T get_sound_number_or_default(const std::string& option_id, T default_value) {
    auto& config = recompui::config::get_sound_config();
    if (!config.has_option(option_id)) {
        return default_value;
    }

    return static_cast<T>(std::get<double>(config.get_option_value(option_id)));
}

void set_general_enum(const std::string& option_id, uint32_t value) {
    auto& config = recompui::config::get_general_config();
    if (config.has_option(option_id)) {
        config.set_option_value(option_id, value);
    }
}

void set_sound_number(const std::string& option_id, int value) {
    auto& config = recompui::config::get_sound_config();
    if (config.has_option(option_id)) {
        config.set_option_value(option_id, static_cast<double>(value));
    }
}

void set_controller_defaults() {
    using recompinput::GameInput;
    using recompinput::InputField;
    using recompinput::set_default_mapping_for_controller;

    // Accept the adapter's B output as well as the standard gamepad X binding.
    set_default_mapping_for_controller(GameInput::B, {
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_X),
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_B),
    });
    set_default_mapping_for_controller(GameInput::BACK_MENU, {
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_X),
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_B),
    });

    // Keep C buttons on the right stick so face buttons do not activate two N64 inputs.
    set_default_mapping_for_controller(GameInput::C_LEFT, {
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX, false),
    });
    set_default_mapping_for_controller(GameInput::C_RIGHT, {
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX, true),
    });
    set_default_mapping_for_controller(GameInput::C_UP, {
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY, false),
    });
    set_default_mapping_for_controller(GameInput::C_DOWN, {
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY, true),
    });
}

void set_control_descriptions() {
    recompinput::set_game_input_description(recompinput::GameInput::Y_AXIS_POS, "Move Up / Menu Up");
    recompinput::set_game_input_description(recompinput::GameInput::Y_AXIS_NEG, "Move Down / Menu Down");
    recompinput::set_game_input_description(recompinput::GameInput::X_AXIS_NEG, "Steer Left / Menu Left");
    recompinput::set_game_input_description(recompinput::GameInput::X_AXIS_POS, "Steer Right / Menu Right");

    recompinput::set_game_input_description(recompinput::GameInput::A, "Jump / Menu Confirm");
    recompinput::set_game_input_description(recompinput::GameInput::B, "Use Blue Item / Menu Cancel");
    recompinput::set_game_input_description(recompinput::GameInput::Z, "Use Red Item");
    recompinput::set_game_input_description(recompinput::GameInput::L, "Not Used");
    recompinput::set_game_input_description(recompinput::GameInput::R, "Not Used");
    recompinput::set_game_input_description(recompinput::GameInput::START, "Pause / Menu Confirm");

    recompinput::set_game_input_description(recompinput::GameInput::C_UP, "Grab (Front)");
    recompinput::set_game_input_description(recompinput::GameInput::C_DOWN, "Grab (Back)");
    recompinput::set_game_input_description(recompinput::GameInput::C_LEFT, "Grab (Left)");
    recompinput::set_game_input_description(recompinput::GameInput::C_RIGHT, "Grab (Right)");

    recompinput::set_game_input_description(recompinput::GameInput::DPAD_UP, "Menu Up");
    recompinput::set_game_input_description(recompinput::GameInput::DPAD_DOWN, "Menu Down");
    recompinput::set_game_input_description(recompinput::GameInput::DPAD_LEFT, "Menu Left");
    recompinput::set_game_input_description(recompinput::GameInput::DPAD_RIGHT, "Menu Right");
}
}

void zelda64::init_config() {
    set_controller_defaults();

    std::filesystem::path recomp_dir = recompui::file::get_app_folder_path();
    if (!recomp_dir.empty()) {
        std::filesystem::create_directories(recomp_dir);
    }

    recompui::config::GeneralTabOptions general_options{};
    general_options.has_rumble_strength = true;
    general_options.has_gyro_sensitivity = false;
    general_options.has_mouse_sensitivity = false;

    auto& general_config = recompui::config::create_general_tab(general_options);
    sk1::launcher::add_region_setting(general_config);
    general_config.add_enum_option(
        two_player_split_screen_direction_option,
        "2-Player Split-Screen Direction",
        "Sets whether two-player races use a top/bottom or left/right split. Changes take effect at the start of the next race.",
        two_player_split_screen_direction_options,
        TwoPlayerSplitScreenDirection::Vertical
    );

    general_config.add_enum_option(
        skip_launcher_option,
        "Skip Launcher",
        "Starts the selected game automatically when the application opens. You can turn this off in the in-game settings.",
        {{0, "Off"}, {1, "On"}},
        0
    );
    // Persist this startup preference even when quitting directly from settings.
    general_config.add_option_change_callback(skip_launcher_option,
        [](auto, auto, recomp::config::OptionChangeContext context) {
            if (context == recomp::config::OptionChangeContext::Permanent) {
                recompui::config::get_general_config().save_config();
            }
        });

    auto& graphics_config = recompui::config::create_graphics_tab();
    // Swap the two inherently hidden options before loading settings so the visible options keep their order.
    // Neither option has index-based callbacks or dependencies; update their ID lookup entries after the swap.
    auto& graphics_schema = const_cast<recomp::config::ConfigSchema&>(graphics_config.get_config_schema());
    auto& developer_mode_index = graphics_schema.options_by_id.at(recompui::config::graphics::options::developer_mode);
    auto& framebuffer_index = graphics_schema.options_by_id.at(recompui::config::graphics::options::hpfb_option);
    std::swap(graphics_schema.options[developer_mode_index], graphics_schema.options[framebuffer_index]);
    std::swap(developer_mode_index, framebuffer_index);
    auto& developer_mode_option = graphics_schema.options[developer_mode_index];
    // update_option_hidden cannot override the schema's inherent hidden flag.
    developer_mode_option.hidden = false;
    developer_mode_option.description =
        "Enables the RT64 debugger and texture dumping tools. Apply this setting and restart the game for changes to "
        "take effect. Press F1 during gameplay to open the debugger.";

    set_control_descriptions();
    recompui::config::create_controls_tab();

    recompui::config::create_sound_tab();

    recompui::config::create_mods_tab();

    recompui::config::finalize();
}

bool zelda64::get_skip_launcher_enabled() {
    return get_general_enum_or_default(skip_launcher_option, 0U) == 1;
}

bool zelda64::get_debug_mode_enabled() {
    return recompui::config::general::get_debug_mode_enabled();
}

bool zelda64::get_vertical_2p_split_screen_enabled() {
    auto direction = get_general_enum_or_default<TwoPlayerSplitScreenDirection>(
        two_player_split_screen_direction_option, TwoPlayerSplitScreenDirection::Vertical);
    return direction == TwoPlayerSplitScreenDirection::Vertical;
}

void zelda64::set_debug_mode_enabled(bool enabled) {
    recompui::config::get_general_config().set_option_value(recompui::config::general::options::debug_mode, enabled);
}

zelda64::AimInvertMode zelda64::get_analog_camera_invert_mode() {
    return get_general_enum_or_default<zelda64::AimInvertMode>(analog_camera_invert_mode_option, zelda64::AimInvertMode::On);
}

void zelda64::set_analog_camera_invert_mode(AimInvertMode mode) {
    set_general_enum(analog_camera_invert_mode_option, static_cast<uint32_t>(mode));
}

zelda64::AimInvertMode zelda64::get_invert_y_axis_mode() {
    return get_general_enum_or_default<zelda64::AimInvertMode>(invert_y_axis_mode_option, zelda64::AimInvertMode::On);
}

void zelda64::set_invert_y_axis_mode(AimInvertMode mode) {
    set_general_enum(invert_y_axis_mode_option, static_cast<uint32_t>(mode));
}

void zelda64::reset_sound_settings() {
    set_main_volume(100);
    set_bgm_volume(100);
    set_sfx_volume(100);
    set_voice_volume(100);
}

void zelda64::set_main_volume(int volume) {
    set_sound_number(recompui::config::sound::options::main_volume, volume);
}

int zelda64::get_main_volume() {
    return get_sound_number_or_default<int>(recompui::config::sound::options::main_volume, 100);
}

void zelda64::set_bgm_volume(int volume) {
    set_sound_number(bgm_volume_option, volume);
}

void zelda64::set_sfx_volume(int volume) {
    set_sound_number(sfx_volume_option, volume);
}

void zelda64::set_voice_volume(int volume) {
    set_sound_number(voice_volume_option, volume);
}

int zelda64::get_bgm_volume() {
    return get_sound_number_or_default<int>(bgm_volume_option, 100);
}

int zelda64::get_sfx_volume() {
    return get_sound_number_or_default<int>(sfx_volume_option, 100);
}

int zelda64::get_voice_volume() {
    return get_sound_number_or_default<int>(voice_volume_option, 100);
}
