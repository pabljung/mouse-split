#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace ms {

enum class Theme { automatic, light, dark };
enum class MonitorAccess { single, all, selected };
inline constexpr std::uint32_t automatic_color = 0x01000000;

struct DeviceTuning {
    int sensitivity_milli = 1000;
    bool swap_buttons = false;
    std::uint32_t color = automatic_color;
};

struct CursorAppearance {
    int scale_percent = 100;
    int opacity_percent = 100;
    int outline_width = 0;
    std::uint32_t outline_color = 0x10141e;
    int style = 0; // Classic, compact, crosshair.
    int name_size = 14;
    int name_opacity_percent = 100;
    int name_position = 0; // Automatic, right, left, above, below.
    bool shadow = false;
    bool click_highlight = false;
};

struct DevicePreferences {
    std::wstring name;
    std::wstring monitor;
    DeviceTuning tuning;
    MonitorAccess access = MonitorAccess::all;
    std::vector<std::wstring> allowed_monitors;
    bool show_name = false;
    CursorAppearance appearance;
};

struct Profile {
    std::wstring name;
    std::map<std::wstring, DevicePreferences> devices;
};

struct Preferences {
    Theme theme = Theme::automatic;
    std::size_t selected = 0;
    std::vector<Profile> profiles{{L"Padrão", {}}};
};

std::filesystem::path preferences_file();
Preferences load_preferences(const std::filesystem::path& path);
void save_preferences(const std::filesystem::path& path, const Preferences& preferences);
bool starts_with_windows();
void set_start_with_windows(bool enable);
std::uint32_t cursor_color(std::size_t index, std::uint32_t requested = automatic_color) noexcept;

}  // namespace ms
