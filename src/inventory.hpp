#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace ms {

struct Device {
    HANDLE handle;
    std::wstring path;
    unsigned buttons;
    unsigned sample_rate;
    bool horizontal_wheel;
};

struct Monitor {
    RECT bounds;
    std::wstring name;
    bool primary;
    std::wstring identity;
};

inline const std::wstring& monitor_key(const Monitor& monitor) noexcept {
    return monitor.identity.empty() ? monitor.name : monitor.identity;
}

std::vector<Device> enumerate_mice();
std::vector<Monitor> enumerate_monitors();

} // namespace ms
