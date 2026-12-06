#include "inventory.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <system_error>
#include <utility>

namespace ms {
namespace {

[[noreturn]] void fail(const char* operation, DWORD error) {
    throw std::system_error(static_cast<int>(error), std::system_category(), operation);
}

bool device_disconnected(DWORD error) {
    return error == ERROR_INVALID_HANDLE || error == ERROR_DEVICE_NOT_CONNECTED ||
           error == ERROR_NOT_FOUND;
}

struct MonitorEnumeration {
    std::vector<Monitor> monitors;
    std::exception_ptr exception;
    DWORD error = ERROR_GEN_FAILURE;
};

BOOL CALLBACK collect_monitor(HMONITOR handle, HDC, LPRECT, LPARAM context) noexcept {
    auto& result = *reinterpret_cast<MonitorEnumeration*>(context);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(handle, &info)) {
        result.error = GetLastError();
        return FALSE;
    }
    try {
        DISPLAY_DEVICEW display{};
        display.cb = sizeof(display);
        std::wstring identity;
        if (EnumDisplayDevicesW(info.szDevice, 0, &display, EDD_GET_DEVICE_INTERFACE_NAME)) {
            identity = display.DeviceID;
        }
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        const auto refresh = EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) &&
                             (mode.dmFields & DM_DISPLAYFREQUENCY) && mode.dmDisplayFrequency > 1
            ? static_cast<unsigned>(mode.dmDisplayFrequency) : 0u;
        result.monitors.push_back(
            {info.rcMonitor, info.szDevice, (info.dwFlags & MONITORINFOF_PRIMARY) != 0,
             std::move(identity), refresh});
    } catch (...) {
        result.exception = std::current_exception();
        return FALSE;
    }
    return TRUE;
}

} // namespace

bool read_mouse_input(HRAWINPUT handle, RAWINPUT& packet) noexcept {
    UINT size = sizeof(packet);
    const auto read = GetRawInputData(handle, RID_INPUT, &packet, &size, sizeof(RAWINPUTHEADER));
    return read != static_cast<UINT>(-1) &&
           read >= offsetof(RAWINPUT, data) + sizeof(RAWMOUSE) &&
           packet.header.dwType == RIM_TYPEMOUSE;
}

std::vector<Device> enumerate_mice() {
    for (int attempt = 0; attempt < 4; ++attempt) {
        UINT count = 0;
        if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) == static_cast<UINT>(-1)) {
            fail("GetRawInputDeviceList(count)", GetLastError());
        }
        std::vector<RAWINPUTDEVICELIST> entries(count);
        UINT listed = GetRawInputDeviceList(entries.data(), &count, sizeof(RAWINPUTDEVICELIST));
        if (listed == static_cast<UINT>(-1)) {
            DWORD error = GetLastError();
            if (error == ERROR_INSUFFICIENT_BUFFER) {
                continue;
            }
            fail("GetRawInputDeviceList(data)", error);
        }

        std::vector<Device> mice;
        for (UINT index = 0; index < listed; ++index) {
            const auto& entry = entries[index];
            if (entry.dwType != RIM_TYPEMOUSE) {
                continue;
            }

            UINT name_length = 0;
            if (GetRawInputDeviceInfoW(entry.hDevice, RIDI_DEVICENAME, nullptr, &name_length) == static_cast<UINT>(-1)) {
                DWORD error = GetLastError();
                if (device_disconnected(error)) {
                    continue;
                }
                fail("GetRawInputDeviceInfoW(name length)", error);
            }
            std::vector<wchar_t> name(name_length + 1, L'\0');
            UINT copied = GetRawInputDeviceInfoW(entry.hDevice, RIDI_DEVICENAME, name.data(), &name_length);
            if (copied == static_cast<UINT>(-1)) {
                DWORD error = GetLastError();
                if (device_disconnected(error) || error == ERROR_INSUFFICIENT_BUFFER) {
                    continue;
                }
                fail("GetRawInputDeviceInfoW(name)", error);
            }
            const auto end = std::find(name.begin(), name.end(), L'\0');
            std::wstring path(name.begin(), end);

            RID_DEVICE_INFO info{};
            info.cbSize = sizeof(info);
            UINT info_length = sizeof(info);
            if (GetRawInputDeviceInfoW(entry.hDevice, RIDI_DEVICEINFO, &info, &info_length) == static_cast<UINT>(-1)) {
                DWORD error = GetLastError();
                if (device_disconnected(error)) {
                    continue;
                }
                fail("GetRawInputDeviceInfoW(device info)", error);
            }
            if (info.dwType == RIM_TYPEMOUSE) {
                mice.push_back({entry.hDevice, std::move(path), info.mouse.dwNumberOfButtons,
                                info.mouse.dwSampleRate, info.mouse.fHasHorizontalWheel != FALSE});
            }
        }
        std::stable_sort(mice.begin(), mice.end(), [](const Device& first, const Device& second) {
            return first.path < second.path;
        });
        return mice;
    }
    fail("GetRawInputDeviceList(changing device list)", ERROR_RETRY);
}

std::vector<Monitor> enumerate_monitors() {
    MonitorEnumeration result;
    SetLastError(ERROR_SUCCESS);
    if (!EnumDisplayMonitors(nullptr, nullptr, collect_monitor, reinterpret_cast<LPARAM>(&result))) {
        if (result.exception) {
            std::rethrow_exception(result.exception);
        }
        const DWORD error = GetLastError();
        fail("EnumDisplayMonitors/GetMonitorInfoW", error == ERROR_SUCCESS ? result.error : error);
    }
    auto& monitors = result.monitors;
    std::stable_sort(monitors.begin(), monitors.end(), [](const Monitor& first, const Monitor& second) {
        if (first.primary != second.primary) {
            return first.primary;
        }
        return first.name < second.name;
    });
    return std::move(monitors);
}

} // namespace ms
