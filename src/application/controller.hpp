#pragma once

#include "diagnostic_log.hpp"
#include "platform/win32/session.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace ms {

// Owns passive Raw Input on the UI thread. The window is hidden and has no Qt
// dependencies, so either the Win32 or Qt event loop can dispatch its messages.
class InputController final {
public:
    explicit InputController(HINSTANCE instance);
    ~InputController();
    InputController(const InputController&) = delete;
    InputController& operator=(const InputController&) = delete;

    void start();
    void stop() noexcept;
    void suspend();
    void resume();
    void refresh();
    void poll();

    const std::vector<Device>& devices() const noexcept { return devices_; }
    const std::vector<Monitor>& monitors() const noexcept { return monitors_; }
    const std::vector<std::uint64_t>& activity_ms() const noexcept { return activity_ms_; }
    const std::vector<std::size_t>& device_numbers() const noexcept { return device_numbers_; }
    bool watching() const noexcept { return watching_; }
    HWND passive_window() const noexcept { return window_; }
    void set_wakeup(std::function<void()> wakeup) { wakeup_ = std::move(wakeup); }
    bool take_inventory_changed() noexcept;
    bool take_activity_changed() noexcept;

    void begin_session(RunConfig config);
    void request_stop() noexcept { stop_requested_ = true; }
    bool session_running() const noexcept { return worker_.joinable(); }
    bool take_session_finished() noexcept;
    int session_outcome() const noexcept { return session_outcome_.load(); }
    DiagnosticLog& log() noexcept { return log_; }

    // Also used by deterministic controller tests.
    void accept_mouse_event(HANDLE source, const RAWMOUSE& mouse, std::uint64_t now);

private:
    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) noexcept;
    void set_registration(bool enabled);
    void session_worker(RunConfig config) noexcept;

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    bool watching_ = false;
    bool inventory_dirty_ = true;
    bool inventory_changed_ = false;
    bool activity_changed_ = false;
    bool session_finished_ = false;
    std::uint64_t last_inventory_ = 0;
    std::vector<Device> devices_;
    std::vector<Monitor> monitors_;
    std::vector<std::uint64_t> activity_ms_;
    std::vector<std::size_t> device_numbers_;
    std::size_t next_device_number_ = 1;
    std::map<std::wstring, std::size_t, std::less<>> saved_numbers_;
    std::map<HANDLE, std::uint64_t> pending_activity_;
    std::function<void()> wakeup_;
    std::thread worker_;
    std::atomic_bool stop_requested_{false};
    std::atomic_bool session_done_{false};
    std::atomic_int session_outcome_{0};
    DiagnosticLog log_;
};

} // namespace ms
