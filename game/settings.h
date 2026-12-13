#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dream::render { struct Frame; }
namespace utdc {
struct Settings {
    int height = 1080;
    bool wide = true;
    std::string fps = "60";
    bool fullscreen = true;
    bool dual = true;
    bool invert = false;
    bool quick = false;
    int bots = -1;  // -1 keeps the game’s starting count
    bool unlock = false;
    bool vsync = true;
};

// Active values and the copy edited by an Options subpage are separate.
inline Settings currentSettings;
enum class SettingsAction { None, Apply, Cancel };
bool settings_open();
SettingsAction poll_settings(Settings& proposed);
void menu_buttons(std::uint16_t mask);
void draw_options(dream::render::Frame& frame);
void save_settings(const Settings& settings);
inline bool verifyOnly = false;
int configure(std::vector<std::string>& args);
std::string data_file(const std::string& relative);
}  // namespace utdc
