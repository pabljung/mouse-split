#include "interceptor.hpp"

#include <array>
#include <future>
#include <system_error>
#include <utility>

namespace ms {
namespace {

constexpr int hotkey_id = 1;
constexpr UINT watchdog_period_ms = 50;
constexpr ULONGLONG max_heartbeat_age_ms = 500;

}  // namespace

thread_local Interceptor* Interceptor::current_ = nullptr;

Interceptor::Interceptor(HWND window, bool install_hook, std::atomic_bool& interrupted,
                         bool hotkey_required)
    : window_(window), interrupted_(interrupted),
      shutdown_(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
    if (!shutdown_) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "CreateEventW");
    }
    std::promise<DWORD> ready;
    auto result = ready.get_future();
    worker_ = std::thread([this, install_hook, hotkey_required, started = std::move(ready)]() mutable {
        MSG message{};
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
        const bool hotkey_registered = RegisterHotKey(nullptr, hotkey_id,
            MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F10) != FALSE;
        if (!hotkey_registered && hotkey_required) {
            const DWORD error = GetLastError();
            started.set_value(error ? error : ERROR_GEN_FAILURE);
            return;
        }

        current_ = this;
        HHOOK hook = nullptr;
        DWORD error = ERROR_SUCCESS;
        if (install_hook) {
            hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, GetModuleHandleW(nullptr), 0);
            if (!hook) {
                error = GetLastError();
                if (error == ERROR_SUCCESS) {
                    error = ERROR_GEN_FAILURE;
                }
            }
        }

        started.set_value(error);
        const HANDLE shutdown = shutdown_.get();
        while (error == ERROR_SUCCESS) {
            const DWORD result = MsgWaitForMultipleObjectsEx(1, &shutdown, watchdog_period_ms,
                QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (result == WAIT_OBJECT_0) {
                break;
            }
            if (result == WAIT_FAILED) {
                emergency(EmergencyCause::watchdog);
                break;
            }
            if (active()) {
                const auto cause = stop_cause();
                if (cause != EmergencyCause::none) emergency(cause);
            }
            if (result == WAIT_OBJECT_0 + 1 && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_HOTKEY && message.wParam == hotkey_id) {
                    emergency(EmergencyCause::hotkey);
                } else if (message.message == WM_QUIT) {
                    emergency(EmergencyCause::external_stop);
                    break;
                }
            }
        }
        disarm();
        if (hook) {
            UnhookWindowsHookEx(hook);
        }
        current_ = nullptr;
        if (hotkey_registered) {
            UnregisterHotKey(nullptr, hotkey_id);
        }
    });

    const DWORD error = result.get();
    if (error != ERROR_SUCCESS) {
        worker_.join();
        throw std::system_error(static_cast<int>(error), std::system_category(),
                                "RegisterHotKey / SetWindowsHookExW");
    }
}

Interceptor::~Interceptor() {
    disarm();
    SetEvent(shutdown_.get());
    worker_.join();
}

void Interceptor::arm(ULONGLONG deadline) {
    deadline_ = deadline;
    beat();
    active_ = true;
}

void Interceptor::beat() {
    last_beat_ = GetTickCount64();
}

void Interceptor::disarm() noexcept {
    active_ = false;
}

bool Interceptor::active() const noexcept {
    return active_.load();
}

EmergencyCause Interceptor::stop_cause() const noexcept {
    const ULONGLONG beat = last_beat_.load();
    const ULONGLONG now = GetTickCount64();
    if (interrupted_.load()) return EmergencyCause::external_stop;
    if (now >= deadline_.load()) return EmergencyCause::deadline;
    return now - beat >= max_heartbeat_age_ms ? EmergencyCause::watchdog : EmergencyCause::none;
}

void Interceptor::emergency(EmergencyCause cause) noexcept {
    EmergencyCause expected = EmergencyCause::none;
    cause_.compare_exchange_strong(expected, cause);
    interrupted_ = true;
    disarm();
    PostMessageW(window_, emergency_message, 0, 0);
}

LRESULT CALLBACK Interceptor::mouse_proc(int code, WPARAM message, LPARAM data) {
    if (code != HC_ACTION || !current_ || !current_->active()) {
        return CallNextHookEx(nullptr, code, message, data);
    }
    auto& self = *current_;
    const auto cause = self.stop_cause();
    if (cause != EmergencyCause::none) {
        self.emergency(cause);
        return CallNextHookEx(nullptr, code, message, data);
    }

    const auto& event = *reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
    if (event.flags & LLMHF_INJECTED) {
        // Our tagged packets must reach Windows. Other injection ends suppression
        // because the session cannot safely arbitrate those interactions.
        if (event.dwExtraInfo == injected_marker) {
            ++self.injected_;
        } else {
            ++self.foreign_injected_;
            self.emergency(EmergencyCause::foreign_injection);
        }
        return CallNextHookEx(nullptr, code, message, data);
    }

    ++self.blocked_;
    switch (message) {
    case WM_MOUSEMOVE:
        ++self.blocked_movement_;
        break;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        ++self.blocked_wheel_;
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
        ++self.blocked_button_;
        break;
    default:
        break;
    }
    return 1;
}

HookStats Interceptor::stats() const noexcept {
    return {blocked_.load(), injected_.load(), foreign_injected_.load(),
            blocked_movement_.load(), blocked_button_.load(), blocked_wheel_.load()};
}

EmergencyCause Interceptor::cause() const noexcept {
    return cause_.load();
}

bool mouse_button_pressed() {
    constexpr std::array<int, 5> buttons{VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    for (const int button : buttons) {
        if (GetAsyncKeyState(button) < 0) {
            return true;
        }
    }
    return false;
}

bool on_input_desktop() {
    const HDESK current = GetThreadDesktop(GetCurrentThreadId());
    BOOL receives_input = FALSE;
    return current && GetUserObjectInformationW(current, UOI_IO, &receives_input,
                                                 sizeof(receives_input), nullptr) && receives_input;
}

}  // namespace ms
