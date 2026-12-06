#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

namespace ms {

inline constexpr UINT emergency_message = WM_APP + 1;
inline constexpr UINT_PTR injected_marker = 0x4D53504C;

struct HookStats {
    std::uint64_t blocked;
    std::uint64_t injected;
    std::uint64_t foreign_injected;
    std::uint64_t blocked_movement;
    std::uint64_t blocked_button;
    std::uint64_t blocked_wheel;
};

enum class EmergencyCause { none, hotkey, watchdog, deadline, foreign_injection, external_stop };

// The hook owns no device state and never touches the renderer or Raw Input queue.
class Interceptor {
public:
    Interceptor(HWND window, bool install_hook, std::atomic_bool& interrupted,
                bool hotkey_required = true);
    ~Interceptor();
    Interceptor(const Interceptor&) = delete;
    Interceptor& operator=(const Interceptor&) = delete;

    void arm(ULONGLONG deadline);
    void beat();
    void disarm() noexcept;
    bool active() const noexcept;
    HookStats stats() const noexcept;
    EmergencyCause cause() const noexcept;

private:
    static LRESULT CALLBACK mouse_proc(int code, WPARAM message, LPARAM data);
    EmergencyCause stop_cause() const noexcept;
    void emergency(EmergencyCause cause) noexcept;

    static thread_local Interceptor* current_;
    HWND window_;
    std::atomic_bool& interrupted_;
    struct CloseEvent {
        void operator()(void* event) const noexcept { CloseHandle(event); }
    };
    std::unique_ptr<void, CloseEvent> shutdown_;
    std::thread worker_;
    std::atomic_bool active_{false};
    std::atomic<ULONGLONG> deadline_{0};
    std::atomic<ULONGLONG> last_beat_{0};
    std::atomic<std::uint64_t> blocked_{0};
    std::atomic<std::uint64_t> injected_{0};
    std::atomic<std::uint64_t> foreign_injected_{0};
    std::atomic<std::uint64_t> blocked_movement_{0};
    std::atomic<std::uint64_t> blocked_button_{0};
    std::atomic<std::uint64_t> blocked_wheel_{0};
    std::atomic<EmergencyCause> cause_{EmergencyCause::none};
};

bool mouse_button_pressed();
bool on_input_desktop();

}  // namespace ms
