#include "sk1_launcher.h"
#include "game_regions.h"
#include "zelda_config.h"
#include "settings_assets.h"

#include <algorithm>
#include <filesystem>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "recompui/recompui.h"

#include "base/ui_launcher.h"
#include "core/ui_context.h"
#include "elements/ui_element.h"
#include "elements/ui_document.h"
#include "elements/ui_image.h"
#include "elements/ui_label.h"
#include "elements/ui_svg.h"
#include "librecomp/game.hpp"
#include "recompui/config.h"
#include "ultramodern/ultramodern.hpp"
#include "util/file.h"

#include "../../lib/rt64/src/contrib/stb/stb_image.h"

namespace {

class Sk1LauncherOption;
Sk1LauncherOption* start_option = nullptr;
Sk1LauncherOption* controls_option = nullptr;
Sk1LauncherOption* settings_option = nullptr;
Sk1LauncherOption* mods_option = nullptr;
Sk1LauncherOption* retry_settings_option = nullptr;

class Sk1LauncherOption : public recompui::Element {
  public:
    Sk1LauncherOption(recompui::ResourceId rid, recompui::Element* parent, const std::string& title,
                      std::function<void()> callback, bool primary)
        : Element(rid, parent,
                  recompui::Events(recompui::EventType::Click, recompui::EventType::Hover, recompui::EventType::Focus,
                                   recompui::EventType::Enable),
                  "button", false),
          callback(std::move(callback)), primary_option(primary) {
        using namespace recompui;

        set_display(Display::Flex);
        set_position(Position::Relative);
        set_align_items(AlignItems::Center);
        set_justify_content(JustifyContent::Center);
        set_width(70.0f, Unit::Percent);
        set_height(78.0f);
        set_margin_bottom(6.0f);
        set_padding(0.0f);
        set_border_width(0.0f);
        set_border_radius(8.0f);
        set_background_color(Color{ 0, 0, 0, 0 });
        set_color(Color{ 16, 129, 224, 255 });
        set_cursor(Cursor::Pointer);
        set_focusable(true);
        set_tab_index_auto();
        if (primary) {
            set_as_primary_focus(true);
            initial_selection_retained = true;
        }

        auto context = get_current_context();
        inactive_board = context.create_element<Svg>(this, "board.svg");
        style_board(inactive_board);
        inactive_board->set_opacity(primary ? 0.0f : 1.0f);

        active_board = context.create_element<Svg>(this, "board-selected.svg");
        style_board(active_board);
        active_board->set_opacity(primary ? 1.0f : 0.0f);

        label = context.create_element<Label>(this, title, recompui::theme::Typography::LabelLG);
        label->set_position(Position::Relative);
        label->set_width(100.0f, Unit::Percent);
        label->set_padding_bottom(10.0f);
        label->set_text_align(TextAlign::Center);
        label->set_font_family("Fredoka");
        label->set_font_weight(600);
        label->set_font_size(36.0f);
        label->set_letter_spacing(3.96f);
        label->set_line_height(36.0f);
        label->set_color(primary ? Color{ 255, 255, 255, 255 } : Color{ 16, 129, 224, 255 });
    }

    void set_title(const std::string& title) {
        label->set_text(title);
    }

  protected:
    std::string_view get_type_name() override {
        return "Sk1LauncherOption";
    }

    void process_event(const recompui::Event& e) override {
        using namespace recompui;

        switch (e.type) {
            case EventType::Click:
                if (is_enabled() && callback) {
                    callback();
                }
                break;
            case EventType::Hover:
                hovered = std::get<EventHover>(e.variant).active;
                if (hovered && !primary_option && start_option != nullptr) {
                    start_option->release_initial_selection();
                }
                update_state();
                break;
            case EventType::Focus:
                focused = std::get<EventFocus>(e.variant).active;
                if (focused && !primary_option && start_option != nullptr) {
                    start_option->release_initial_selection();
                }
                update_state();
                break;
            case EventType::Enable:
                enabled = std::get<EventEnable>(e.variant).active;
                set_cursor(enabled ? Cursor::Pointer : Cursor::None);
                set_focusable(enabled);
                update_state();
                break;
            default:
                break;
        }
    }

  private:
    std::function<void()> callback;
    recompui::Svg* inactive_board = nullptr;
    recompui::Svg* active_board = nullptr;
    recompui::Label* label = nullptr;
    bool primary_option = false;
    bool hovered = false;
    bool focused = false;
    bool enabled = true;
    bool initial_selection_retained = false;

  public:
    void release_initial_selection() {
        initial_selection_retained = false;
        update_state();
    }

  private:

    static void style_board(recompui::Svg* board) {
        using namespace recompui;

        board->set_position(Position::Absolute);
        board->set_inset(0.0f);
        board->set_width(100.0f, Unit::Percent);
        board->set_height(100.0f, Unit::Percent);
        board->set_pointer_events(PointerEvents::None);
    }

    void update_state() {
        bool active = enabled && (hovered || focused || initial_selection_retained);
        inactive_board->set_opacity(active ? 0.0f : 1.0f);
        active_board->set_opacity(active ? 1.0f : 0.0f);
        label->set_color(active ? recompui::Color{ 255, 255, 255, 255 } : recompui::Color{ 16, 129, 224, 255 });
        set_opacity(enabled ? 1.0f : 0.5f);

        auto transform = Rml::MakeShared<Rml::Transform>();
        transform->AddPrimitive(Rml::Transforms::Scale2D(active ? 1.05f : 1.0f, active ? 1.05f : 1.0f));
        animate_property(Rml::PropertyId::Transform,
                         Rml::Property(Rml::Variant(std::move(transform)), Rml::Unit::TRANSFORM), 0.18f,
                         Rml::Tween{ Rml::Tween::Back, Rml::Tween::Out });
    }
};

bool rom_valid = false;
bool settings_ready = false;
std::string settings_error;
std::function<void()> pending_region_action;
std::mutex region_action_mutex;

void queue_region_action(std::function<void()> action) {
    std::lock_guard lock{region_action_mutex};
    pending_region_action = std::move(action);
}
bool initial_focus_pending = false;
bool startup_pending = true;
std::u8string game_id;
std::string mod_game_id;

std::vector<recomp::GameEntry> games;
size_t selected_game = 0;
bool syncing_region_setting = false;
bool region_updates_installed = false;
constexpr const char* region_setting_id = "game_region";

void sync_region_setting() {
    auto& config = recompui::config::get_general_config();
    syncing_region_setting = true;
    config.update_option_value(region_setting_id, uint32_t(game_id == u8"snowboardkids.n64.pal" ? 2 : game_id == u8"snowboardkids.n64.jp" ? 1 : 0));
    syncing_region_setting = false;
}

void process_region_action() {
    std::function<void()> action;
    {
        std::lock_guard lock{region_action_mutex};
        action = std::exchange(pending_region_action, {});
    }
    if (!action) return;
    auto previous = recompui::try_close_current_context();
    auto launcher = recompui::get_launcher_context_id();
    launcher.open();
    action();
    launcher.close();
    if (previous != recompui::ContextId::null()) previous.open();
}

// The settings context also processes picker results while a game is running.
class RegionUpdates : public recompui::Element {
public:
    RegionUpdates(recompui::ResourceId id, recompui::Element* parent)
        : Element(id, parent, recompui::Events(recompui::EventType::Update)) {
        set_display(recompui::Display::None);
        queue_update();
    }
protected:
    void process_event(const recompui::Event&) override {
        process_region_action();
        queue_update();
    }
};

void update_settings_options() {
    for (auto* option : {controls_option,settings_option,mods_option})
        if (option) option->set_enabled(settings_ready);
    if (retry_settings_option)
        retry_settings_option->set_display(rom_valid && !settings_ready ? recompui::Display::Flex : recompui::Display::None);
}

void install_region_updates() {
    if (!settings_ready || region_updates_installed) return;
    auto context = recompui::config::get_config_context_id();
    if (context == recompui::ContextId::null()) return;
    auto previous = recompui::try_close_current_context();
    context.open();
    context.create_element<RegionUpdates>(context.get_root_element());
    context.close();
    if (previous != recompui::ContextId::null()) previous.open();
    region_updates_installed = true;
}

void prepare_selected_settings() {
    if (settings_ready) return;
    settings_ready = false;
    recompui::config::set_available(false);
    if (rom_valid) {
        settings_ready = sk1::prepare_settings_assets(games[selected_game], games, settings_error);
        if (!settings_ready) std::fprintf(stderr,"Native settings assets: %s\n",settings_error.c_str());
    }
    install_region_updates();
    update_settings_options();
}

void select_game(size_t index) {
    selected_game = index;
    game_id = games[index].game_id;
    mod_game_id = games[index].mod_game_id;
    rom_valid = recomp::is_rom_valid(game_id);
    if (!ultramodern::is_game_started()) recompui::update_game_mod_id(mod_game_id);
    sync_region_setting();
    recompui::config::get_general_config().save_config();
    if (rom_valid) {
        std::ofstream preference{recomp::get_config_path() / "game_region.txt"};
        preference << reinterpret_cast<const char*>(game_id.c_str());
    }
    if (start_option != nullptr) {
        start_option->set_title(rom_valid ? "Start game" : "Select ROM");
    }
    prepare_selected_settings();
}

constexpr const char* launcher_background_src = "?/sk1_launcher/background";
constexpr const char* launcher_rock_src = "?/sk1_launcher/rock";
constexpr const char* launcher_logo_src = "?/sk1_launcher/logo";

std::vector<char> read_asset_bytes(const char* asset_name) {
    std::filesystem::path path = recompui::file::get_asset_path(asset_name);
    std::ifstream file{ path, std::ios::binary };
    if (!file) {
        return {};
    }

    return { std::istreambuf_iterator<char>{ file }, std::istreambuf_iterator<char>{} };
}

void queue_launcher_png_assets() {
    std::vector<char> logo_bytes = read_asset_bytes("logo.png");
    if (!logo_bytes.empty()) {
        recompui::release_image(launcher_logo_src);
        recompui::queue_image_from_bytes_file(launcher_logo_src, logo_bytes);
    }

    std::vector<char> background_bytes = read_asset_bytes("launcher_background.png");
    if (!background_bytes.empty()) {
        int width = 0;
        int height = 0;
        stbi_uc* background_rgba =
            stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(background_bytes.data()),
                                  static_cast<int>(background_bytes.size()), &width, &height, nullptr, 4);

        if (background_rgba != nullptr && width > 0 && height > 0) {
            std::vector<char> rgba_bytes{ reinterpret_cast<char*>(background_rgba),
                                          reinterpret_cast<char*>(background_rgba) + (width * height * 4) };
            recompui::release_image(launcher_background_src);
            recompui::queue_image_from_bytes_rgba32(launcher_background_src, rgba_bytes, width, height);
        }

        if (background_rgba != nullptr) {
            stbi_image_free(background_rgba);
        }
    }

    std::vector<char> rock_bytes = read_asset_bytes("rock.png");
    if (!rock_bytes.empty()) {
        recompui::release_image(launcher_rock_src);
        recompui::queue_image_from_bytes_file(launcher_rock_src, rock_bytes);
    }
}

void open_config_tab(std::string_view tab_id) {
    if (!settings_ready) return;
    recompui::update_game_mod_id(mod_game_id);
    recompui::config::set_tab(std::string{ tab_id });
    recompui::config::open();
}

void choose_rom(std::optional<size_t> requested_region = std::nullopt) {
    recompui::file::open_file_dialog([requested_region](bool success, const std::filesystem::path& path) {
        // Apply picker results during the next UI update, after the native dialog returns.
        queue_region_action([success, path, requested_region]() {
            if (!success) return;

            std::u8string detected_id;
            recomp::RomValidationError rom_error = sk1::import_rom(path, requested_region ? std::span<const recomp::GameEntry>{&games[*requested_region], 1} : games, detected_id);
            if (rom_error == recomp::RomValidationError::Good) {
                for (size_t index = 0; index < games.size(); ++index) {
                    if (games[index].game_id == detected_id) {
                        select_game(index);
                        break;
                    }
                }
            }
            std::string message;
            switch (rom_error) {
                case recomp::RomValidationError::Good:
                    return;
                case recomp::RomValidationError::FailedToOpen:
                    message = "Failed to open ROM file.";
                    break;
                case recomp::RomValidationError::NotARom:
                    message = "This file is not a valid Nintendo 64 ROM. Select an extracted .z64, .n64, or .v64 file.";
                    break;
                case recomp::RomValidationError::IncorrectRom:
                    message = "This ROM is not the correct game.";
                    break;
                case recomp::RomValidationError::NotYet:
                    message = "This game isn't supported yet.";
                    break;
                case recomp::RomValidationError::IncorrectVersion:
                    message = "This ROM is the correct game, but the wrong version. "
                              "This project supports the original USA, Japan and Europe N64 releases.";
                    break;
                case recomp::RomValidationError::OtherError:
                    message = "An unknown error has occurred.";
                    break;
            }
            if (requested_region) {
                if (rom_error == recomp::RomValidationError::IncorrectRom ||
                    rom_error == recomp::RomValidationError::IncorrectVersion) {
                    message = "Select the original Snowboard Kids " +
                        std::string(games[*requested_region].game_id == u8"snowboardkids.n64.pal" ? "PAL (Europe)" :
                                games[*requested_region].game_id == u8"snowboardkids.n64.jp" ?
                            "NTSC-J (Japan)" : "NTSC-U (USA)") + " ROM.";
                }
                recompui::open_info_prompt("ROM Not Added", message, "OK", []() {});
            } else {
                recompui::message_box(message.c_str());
            }
        });
    });
}

std::string region_name(size_t index) {
    return games[index].game_id == u8"snowboardkids.n64.pal" ? "PAL" : games[index].game_id == u8"snowboardkids.n64.jp" ? "NTSC-J" : "NTSC-U";
}

void select_or_request_region(size_t index) {
    queue_region_action([index]() {
        if (recomp::is_rom_valid(games[index].game_id)) {
            select_game(index);
            return;
        }
        recompui::open_choice_prompt("ROM Required",
            "Add a Snowboard Kids " + region_name(index) + " ROM to select this region.",
            "Select ROM", "Cancel", [index]() {
                queue_region_action([index]() { choose_rom(index); });
            }, []() {});
    });
}

void request_region(uint32_t region) {
    const auto requested_id = region == 2 ? u8"snowboardkids.n64.pal" : region == 1 ? u8"snowboardkids.n64.jp" : u8"snowboardkids.n64.us";
    for (size_t index = 0; index < games.size(); ++index) {
        if (games[index].game_id != requested_id) continue;
        select_or_request_region(index);
        return;
    }
}

void start_or_select_rom() {
    if (!rom_valid) {
        choose_rom();
        return;
    }
    recompui::update_game_mod_id(mod_game_id);
    if (sk1::start_game(game_id)) {
        recompui::hide_all_contexts();
    } else {
        recompui::message_box("Could not restart the application. Close it and reopen it to use the selected ROM.");
    }
}

void on_launcher_init(recompui::LauncherMenu* menu) {
    using namespace recompui;

    start_option = nullptr;
    controls_option = settings_option = mods_option = retry_settings_option = nullptr;
    // Stored ROMs have been validated by the runtime by the time the launcher opens.
    std::ifstream preference{recomp::get_config_path() / "game_region.txt"};
    std::string saved_id;
    preference >> saved_id;
    size_t index_to_select = 0;
    bool found_stored_rom = false;
    for (size_t index = 0; index < games.size(); ++index) {
        if (!recomp::is_rom_valid(games[index].game_id)) continue;
        if (!found_stored_rom) {
            index_to_select = index;
            found_stored_rom = true;
        }
        if (saved_id == reinterpret_cast<const char*>(games[index].game_id.c_str())) {
            index_to_select = index;
            break;
        }
    }
    select_game(index_to_select);

    auto context = get_current_context();
    queue_launcher_png_assets();
    menu->remove_default_title();

    menu->get_background_container()->clear_children();
    menu->get_menu_container()->clear_children();

    auto* background = context.create_element<Image>(menu, launcher_background_src);
    background->set_position(Position::Absolute);
    background->set_top(50.0f, Unit::Percent);
    background->set_left(0.0f);
    background->set_width(100.0f, Unit::Percent);
    background->set_height_auto();
    background->set_translate_2D(0.0f, -50.0f, Unit::Percent);
    background->set_pointer_events(PointerEvents::None);

    auto* logo = context.create_element<Image>(menu, launcher_logo_src);
    logo->set_position(Position::Absolute);
    logo->set_top(20.0f);
    logo->set_left(30.0f);
    logo->set_width(620.0f);
    // Height follows the artwork's own aspect ratio to keep the wordmark's proportions.
    logo->set_height_auto();
    logo->set_pointer_events(PointerEvents::None);

    auto* version_group = context.create_element<Element>(menu);
    version_group->set_display(Display::Flex);
    version_group->set_position(Position::Absolute);
    version_group->set_left(27.0f);
    version_group->set_bottom(20.0f);
    version_group->set_width(220.0f);
    version_group->set_height(112.0f);
    version_group->set_align_items(AlignItems::Center);
    version_group->set_justify_content(JustifyContent::Center);

    auto* rock = context.create_element<Image>(version_group, launcher_rock_src);
    rock->set_position(Position::Absolute);
    rock->set_top(3.0f);
    rock->set_left(0.0f);
    rock->set_width(100.0f, Unit::Percent);
    rock->set_height(100.0f, Unit::Percent);
    rock->set_pointer_events(PointerEvents::None);

    auto* version = context.create_element<Label>(version_group, "v" + recomp::get_project_version().to_string(),
                                                  LabelStyle::Small);
    version->set_position(Position::Relative);
    version->set_top(-2.0f);
    version->set_left(-2.0f);
    version->set_font_family("Fredoka");
    version->set_font_size(27.0f);
    version->set_font_weight(400);
    version->set_line_height(27.0f);
    version->set_color(Color{ 255, 255, 255, 230 });

    Element* menu_container = context.create_element<Element>(menu);
    menu_container->set_position(Position::Absolute);
    menu_container->set_top(0.0f);
    menu_container->set_right(0.0f);
    menu_container->set_bottom(0.0f);
    menu_container->set_width(650.0f);
    menu_container->set_height(100.0f, Unit::Percent);
    menu_container->set_padding_right(40.0f);
    menu_container->set_padding_bottom(34.0f);
    menu_container->set_display(Display::Flex);
    menu_container->set_flex_direction(FlexDirection::Column);
    menu_container->set_align_items(AlignItems::FlexEnd);
    menu_container->set_justify_content(JustifyContent::FlexEnd);
    menu_container->set_as_navigation_container(NavigationType::Vertical);
    menu_container->set_nav_wrapping(true);

    start_option = context.create_element<Sk1LauncherOption>(menu_container, rom_valid ? "Start game" : "Select ROM",
                                                             start_or_select_rom, true);
    context.set_autofocus_element(start_option);
    initial_focus_pending = true;

    controls_option = context.create_element<Sk1LauncherOption>(
        menu_container, "Controls", []() { open_config_tab(recompui::config::controls::id); }, false);
    settings_option = context.create_element<Sk1LauncherOption>(
        menu_container, "Settings", []() { open_config_tab(recompui::config::general::id); }, false);
    mods_option = context.create_element<Sk1LauncherOption>(
        menu_container, "Mods", []() { open_config_tab(recompui::config::mods::id); }, false);
    retry_settings_option = context.create_element<Sk1LauncherOption>(menu_container,"Retry settings",[]() {
        prepare_selected_settings();
        if (!settings_ready) recompui::message_box("Settings could not be prepared. Try selecting your ROM again.");
    },false);
    context.create_element<Sk1LauncherOption>(menu_container, "Exit", []() { ultramodern::quit(); }, false);
    update_settings_options();
}

void on_launcher_update(recompui::LauncherMenu*) {
    install_region_updates();
    process_region_action();
    if (startup_pending) {
        startup_pending = false;
        // The first launcher update runs after runtime initialization and before
        // rendering. Hide its document here so no launcher frame is presented.
        if (auto requested = sk1::take_startup_game()) {
            for (size_t index = 0; index < games.size(); ++index) {
                if (games[index].game_id == *requested) {
                    initial_focus_pending = false;
                    if (recomp::is_rom_valid(games[index].game_id)) {
                        select_game(index);
                        start_or_select_rom();
                    } else {
                        select_or_request_region(index);
                    }
                    return;
                }
            }
        }
        if (rom_valid && settings_ready && zelda64::get_skip_launcher_enabled()) {
            start_or_select_rom();
            return;
        }
    }
    if (initial_focus_pending && start_option != nullptr) {
        start_option->focus();
        initial_focus_pending = false;
    }
}

} // namespace

namespace sk1::launcher {

void add_region_setting(recomp::config::Config& config) {
    config.add_enum_option(region_setting_id, "Game Region",
        "Selects which version starts when you launch the game. Changes apply to your next game launch.",
        {{0, "NTSC-U"}, {1, "NTSC-J"}, {2, "PAL"}}, 0);
    // Put the application-owned choice first, before registering index-based callbacks.
    auto& schema = const_cast<recomp::config::ConfigSchema&>(config.get_config_schema());
    std::rotate(schema.options.begin(), schema.options.end() - 1, schema.options.end());
    for (size_t i = 0; i < schema.options.size(); ++i) schema.options_by_id[schema.options[i].id] = i;
    config.add_option_change_callback(region_setting_id,
        [](auto value, auto, recomp::config::OptionChangeContext context) {
            if (syncing_region_setting || context != recomp::config::OptionChangeContext::Permanent) return;
            const auto requested = std::get<uint32_t>(value);
            // Keep the current selection until the requested ROM is available.
            sync_region_setting();
            request_region(requested);
        });
}

void register_callbacks(std::span<const recomp::GameEntry> supported) {
    games.assign(supported.begin(), supported.end());
    game_id = games[selected_game].game_id;
    mod_game_id = games[selected_game].mod_game_id;

    recompui::register_launcher_init_callback(on_launcher_init);
    recompui::register_launcher_update_callback(on_launcher_update);
    recompui::config::set_modal_on_close_callback([]() {
        if (start_option != nullptr) {
            start_option->blur();
        }
    });
}

} // namespace sk1::launcher
