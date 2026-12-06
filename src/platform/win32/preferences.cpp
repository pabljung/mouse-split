#include "preferences.hpp"

#include <windows.h>
#include <shlobj.h>

#include <array>
#include <atomic>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace ms {
namespace {

constexpr char signature[] = "MouseSplit preferences 1";
constexpr std::uintmax_t max_file_size = 1024 * 1024;
constexpr wchar_t run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t run_value[] = L"MouseSplit";

[[noreturn]] void invalid_preferences() {
    throw std::runtime_error("O arquivo de configurações do MouseSplit é inválido.");
}

[[noreturn]] void windows_error(const char* operation, DWORD error) {
    throw std::system_error(static_cast<int>(error), std::system_category(), operation);
}

std::string encode(const std::wstring& text) {
    if (text.empty()) return {};
    if (text.size() > 1024 || text.find_first_of(L"\r\n") != std::wstring::npos ||
        text.find(L'\0') != std::wstring::npos) {
        invalid_preferences();
    }
    const auto size = static_cast<int>(text.size());
    const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size,
                                           nullptr, 0, nullptr, nullptr);
    if (count <= 0) invalid_preferences();
    std::string encoded(static_cast<std::size_t>(count), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, encoded.data(),
                            count, nullptr, nullptr) != count) {
        invalid_preferences();
    }
    return encoded;
}

std::wstring decode(const std::string& text) {
    if (text.empty()) return {};
    if (text.size() > 4096) invalid_preferences();
    const auto size = static_cast<int>(text.size());
    const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
    if (count <= 0 || count > 1024) invalid_preferences();
    std::wstring decoded(static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, decoded.data(), count) != count ||
        decoded.find_first_of(L"\r\n") != std::wstring::npos || decoded.find(L'\0') != std::wstring::npos) {
        invalid_preferences();
    }
    return decoded;
}

bool valid_tuning(const DeviceTuning& tuning) {
    return tuning.sensitivity_milli >= 250 && tuning.sensitivity_milli <= 4000 &&
           tuning.color <= automatic_color;
}

bool valid_appearance(const CursorAppearance& value) {
    return value.scale_percent >= 50 && value.scale_percent <= 200 &&
           value.opacity_percent >= 20 && value.opacity_percent <= 100 &&
           value.outline_width >= 0 && value.outline_width <= 4 &&
           value.outline_color <= 0xffffff && value.style >= 0 && value.style <= 2 &&
           value.name_size >= 10 && value.name_size <= 24 &&
           value.name_opacity_percent >= 25 && value.name_opacity_percent <= 100 &&
           value.name_position >= 0 && value.name_position <= 4;
}

void validate(const Preferences& preferences) {
    if (preferences.profiles.empty() || preferences.selected >= preferences.profiles.size() ||
        static_cast<unsigned>(preferences.theme) > static_cast<unsigned>(Theme::dark)) {
        invalid_preferences();
    }
    for (const auto& profile : preferences.profiles) {
        if (profile.name.empty()) invalid_preferences();
        for (const auto& entry : profile.devices) {
            const auto& device = entry.second;
            if (entry.first.empty() || !valid_tuning(device.tuning) ||
                !valid_appearance(device.appearance) ||
                static_cast<unsigned>(device.access) > static_cast<unsigned>(MonitorAccess::selected) ||
                (device.access == MonitorAccess::selected && device.allowed_monitors.empty())) invalid_preferences();
            for (const auto& monitor : device.allowed_monitors) {
                if (monitor.empty()) invalid_preferences();
            }
        }
    }
}

std::wstring startup_command() {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        windows_error("GetModuleFileNameW", GetLastError());
    }
    path.resize(length);
    return L"\"" + path + L"\" --startup";
}

}  // namespace

std::filesystem::path preferences_file() {
    PWSTR buffer = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &buffer);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> folder(buffer, CoTaskMemFree);
    if (FAILED(result) || !folder) {
        throw std::system_error(static_cast<int>(result), std::system_category(), "SHGetKnownFolderPath");
    }
    return std::filesystem::path(folder.get()) / L"MouseSplit" / L"preferences.txt";
}

Preferences load_preferences(const std::filesystem::path& path) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error == std::errc::no_such_file_or_directory) return {};
    if (error) throw std::system_error(error, "MouseSplit preferences");
    if (size > max_file_size) invalid_preferences();

    std::ifstream input(path, std::ios::binary);
    std::string line;
    if (!std::getline(input, line) || line != signature) invalid_preferences();
    Preferences preferences;
    preferences.profiles.clear();
    bool metadata = false;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind == "state" && !metadata && preferences.profiles.empty()) {
            unsigned theme;
            if (!(row >> theme >> preferences.selected) ||
                theme > static_cast<unsigned>(Theme::dark)) invalid_preferences();
            preferences.theme = static_cast<Theme>(theme);
            metadata = true;
        } else if (kind == "profile" && metadata) {
            std::string name;
            if (!(row >> std::quoted(name))) invalid_preferences();
            preferences.profiles.push_back({decode(name), {}});
        } else if (kind == "device" && !preferences.profiles.empty()) {
            std::string identity, name, monitor;
            DeviceTuning tuning;
            unsigned swapped;
            if (!(row >> std::quoted(identity) >> std::quoted(name) >> std::quoted(monitor) >>
                  tuning.sensitivity_milli >> swapped >> tuning.color) || swapped > 1) {
                invalid_preferences();
            }
            tuning.swap_buttons = swapped != 0;
            auto device = DevicePreferences{decode(name), decode(monitor), tuning};
            // Version 1 files ended after the color. Keep their single-display policy.
            device.access = MonitorAccess::single;
            row >> std::ws;
            if (!row.eof()) {
                unsigned access, show_name;
                std::size_t count;
                if (!(row >> access >> show_name >> count) || access > 2 || show_name > 1 || count > max_file_size) {
                    invalid_preferences();
                }
                device.access = static_cast<MonitorAccess>(access);
                device.show_name = show_name != 0;
                for (std::size_t index = 0; index < count; ++index) {
                    std::string allowed;
                    if (!(row >> std::quoted(allowed))) invalid_preferences();
                    device.allowed_monitors.push_back(decode(allowed));
                }
                row >> std::ws;
                // Older profile rows end after monitor access and use the default appearance.
                if (!row.eof()) {
                    auto& appearance = device.appearance;
                    unsigned shadow, click_highlight;
                    if (!(row >> appearance.scale_percent >> appearance.opacity_percent >>
                          appearance.outline_width >> appearance.outline_color >> appearance.style >>
                          appearance.name_size >> appearance.name_opacity_percent >>
                          appearance.name_position >> shadow >> click_highlight) ||
                        shadow > 1 || click_highlight > 1) invalid_preferences();
                    appearance.shadow = shadow != 0;
                    appearance.click_highlight = click_highlight != 0;
                }
            }
            if (!preferences.profiles.back().devices.emplace(decode(identity), std::move(device)).second) {
                invalid_preferences();
            }
        } else {
            invalid_preferences();
        }
        row >> std::ws;
        if (!row.eof()) invalid_preferences();
    }
    if (!input.eof() || input.bad()) invalid_preferences();
    validate(preferences);
    return preferences;
}

void save_preferences(const std::filesystem::path& path, const Preferences& preferences) {
    validate(preferences);
    std::ostringstream contents;
    contents << signature << '\n' << "state " << static_cast<unsigned>(preferences.theme)
             << ' ' << preferences.selected << '\n';
    for (const auto& profile : preferences.profiles) {
        contents << "profile " << std::quoted(encode(profile.name)) << '\n';
        for (const auto& entry : profile.devices) {
            const auto& device = entry.second;
            contents << "device " << std::quoted(encode(entry.first)) << ' '
                     << std::quoted(encode(device.name)) << ' ' << std::quoted(encode(device.monitor))
                     << ' ' << device.tuning.sensitivity_milli << ' ' << device.tuning.swap_buttons
                     << ' ' << device.tuning.color << ' ' << static_cast<unsigned>(device.access)
                     << ' ' << device.show_name << ' ' << device.allowed_monitors.size();
            for (const auto& monitor : device.allowed_monitors) {
                contents << ' ' << std::quoted(encode(monitor));
            }
            const auto& appearance = device.appearance;
            contents << ' ' << appearance.scale_percent << ' ' << appearance.opacity_percent << ' '
                     << appearance.outline_width << ' ' << appearance.outline_color << ' '
                     << appearance.style << ' ' << appearance.name_size << ' '
                     << appearance.name_opacity_percent << ' ' << appearance.name_position << ' '
                     << appearance.shadow << ' ' << appearance.click_highlight;
            contents << '\n';
        }
    }
    const std::string data = contents.str();
    if (data.size() > max_file_size) invalid_preferences();
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    // Write beside the destination so the final replacement stays on the same volume.
    static std::atomic_uint suffix{0};
    auto temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
                 std::to_wstring(++suffix) + L".tmp";
    try {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.exceptions(std::ios::badbit | std::ios::failbit);
        output.write(data.data(), static_cast<std::streamsize>(data.size()));
        output.close();
        if (!MoveFileExW(temporary.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            windows_error("MoveFileExW", GetLastError());
        }
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}

bool starts_with_windows() {
    std::array<wchar_t, 512> existing{};
    DWORD bytes = sizeof(existing);
    const LSTATUS result = RegGetValueW(HKEY_CURRENT_USER, run_key, run_value, RRF_RT_REG_SZ,
                                        nullptr, existing.data(), &bytes);
    if (result == ERROR_FILE_NOT_FOUND) return false;
    if (result != ERROR_SUCCESS) windows_error("RegGetValueW", static_cast<DWORD>(result));
    return existing.data() == startup_command();
}

void set_start_with_windows(bool enable) {
    if (!enable) {
        const LSTATUS result = RegDeleteKeyValueW(HKEY_CURRENT_USER, run_key, run_value);
        if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND) {
            windows_error("RegDeleteKeyValueW", static_cast<DWORD>(result));
        }
        return;
    }
    const auto command = startup_command();
    if (command.size() >= 260) {
        throw std::runtime_error("O caminho do executável é longo demais para iniciar com o Windows.");
    }
    const DWORD bytes = static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t));
    const LSTATUS result = RegSetKeyValueW(HKEY_CURRENT_USER, run_key, run_value,
                                          REG_SZ, command.c_str(), bytes);
    if (result != ERROR_SUCCESS) windows_error("RegSetKeyValueW", static_cast<DWORD>(result));
}

std::uint32_t cursor_color(std::size_t index, std::uint32_t requested) noexcept {
    constexpr std::array<std::uint32_t, 6> palette{
        0x50DEC0, 0xE66CD2, 0xFFD562, 0x68A8FF, 0xFF816B, 0xC3DC69};
    return requested < automatic_color ? requested : palette[index % palette.size()];
}

}  // namespace ms
