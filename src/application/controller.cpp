#include "controller.hpp"

#include "platform/win32/interceptor.hpp"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ms {
namespace {

constexpr wchar_t controller_class[] = L"MouseSplit.InputController";
constexpr UINT worker_finished_message = WM_APP + 33;

void fail(const char* operation) {
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
}

} // namespace

InputController::InputController(HINSTANCE instance) : instance_(instance) {}

InputController::~InputController() {
    stop();
}

void InputController::start() {
    if (window_) return;
    WNDCLASSW type{};
    type.hInstance = instance_;
    type.lpszClassName = controller_class;
    type.lpfnWndProc = window_proc;
    if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        fail("RegisterClassW(InputController)");
    }
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, controller_class,
                              L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance_, this);
    if (!window_) fail("CreateWindowExW(InputController)");
    try {
        set_registration(true);
        refresh();
    } catch (...) {
        if (watching_) {
            RAWINPUTDEVICE mouse{1, 2, RIDEV_REMOVE, nullptr};
            RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
            watching_ = false;
        }
        DestroyWindow(window_);
        window_ = nullptr;
        throw;
    }
}

void InputController::stop() noexcept {
    stop_requested_ = true;
    if (worker_.joinable()) worker_.join();
    if (watching_) {
        RAWINPUTDEVICE mouse{1, 2, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
        watching_ = false;
    }
    if (window_) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
}

void InputController::set_registration(bool enabled) {
    if (watching_ == enabled) return;
    const DWORD flags = enabled ? RIDEV_INPUTSINK | RIDEV_DEVNOTIFY : RIDEV_REMOVE;
    const RAWINPUTDEVICE mouse{1, 2, flags, enabled ? window_ : nullptr};
    if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse))) fail("RegisterRawInputDevices(InputController)");
    watching_ = enabled;
}

void InputController::suspend() {
    set_registration(false);
}

void InputController::resume() {
    if (worker_.joinable()) throw std::logic_error("Cannot resume passive input during a session");
    set_registration(true);
    refresh();
}

void InputController::refresh() {
    inventory_dirty_ = true;
    auto devices = enumerate_mice();
    auto monitors = enumerate_monitors();
    std::vector<std::uint64_t> activity(devices.size());
    std::vector<std::size_t> numbers(devices.size());
    for (std::size_t index = 0; index < devices.size(); ++index) {
        const auto& device = devices[index];
        // Use the collection path to retain its display number across reconnects.
        // Activity belongs to the current handle, which can change on reconnect.
        const auto previous = std::find_if(devices_.begin(), devices_.end(),
            [&device](const Device& old) {
                return device.path.empty() ? old.handle == device.handle : old.path == device.path;
            });
        if (previous != devices_.end() && previous->handle == device.handle) {
            activity[index] = activity_ms_[static_cast<std::size_t>(previous - devices_.begin())];
        }
        if (previous != devices_.end()) {
            numbers[index] = device_numbers_[static_cast<std::size_t>(previous - devices_.begin())];
        } else if (!device.path.empty()) {
            const auto [slot, added] = saved_numbers_.try_emplace(device.path, next_device_number_);
            numbers[index] = slot->second;
            if (added) ++next_device_number_;
        } else {
            numbers[index] = next_device_number_++;
        }
        if (const auto pending = pending_activity_.find(device.handle); pending != pending_activity_.end()) {
            activity[index] = (std::max)(activity[index], pending->second);
        }
    }
    const bool device_change = devices.size() != devices_.size() ||
        !std::equal(devices.begin(), devices.end(), devices_.begin(),
            [](const Device& a, const Device& b) {
                return a.handle == b.handle && a.path == b.path;
            });
    const bool display_change = monitors.size() != monitors_.size() ||
        !std::equal(monitors.begin(), monitors.end(), monitors_.begin(),
            [](const Monitor& a, const Monitor& b) {
                return a.name == b.name && monitor_key(a) == monitor_key(b) &&
                       a.primary == b.primary && a.refresh_hz == b.refresh_hz &&
                       EqualRect(&a.bounds, &b.bounds);
            });
    devices_ = std::move(devices);
    monitors_ = std::move(monitors);
    activity_ms_ = std::move(activity);
    device_numbers_ = std::move(numbers);
    pending_activity_.clear();
    last_inventory_ = GetTickCount64();
    inventory_dirty_ = false;
    inventory_changed_ |= device_change || display_change;
    activity_changed_ |= device_change;
}

void InputController::poll() {
    if (worker_.joinable()) {
        if (!session_done_) return;
        worker_.join();
        session_finished_ = true;
        inventory_dirty_ = true;
    }
    // The worker has released Raw Input by the time it is joined.
    if (session_finished_ && !watching_) set_registration(true);
    if (inventory_dirty_) refresh();
}

bool InputController::take_inventory_changed() noexcept {
    return std::exchange(inventory_changed_, false);
}

bool InputController::take_activity_changed() noexcept {
    return std::exchange(activity_changed_, false);
}

bool InputController::take_session_finished() noexcept {
    return std::exchange(session_finished_, false);
}

void InputController::accept_mouse_event(HANDLE source, const RAWMOUSE& mouse, std::uint64_t now) {
    if (!watching_ || !source || mouse.ulExtraInformation == injected_marker ||
        (!mouse.lLastX && !mouse.lLastY && !(mouse.usFlags & MOUSE_MOVE_ABSOLUTE) &&
         !mouse.usButtonFlags)) return;
    const auto found = std::find_if(devices_.begin(), devices_.end(),
        [source](const Device& device) { return device.handle == source; });
    if (found == devices_.end()) {
        pending_activity_[source] = now;
        if (!inventory_dirty_ && now - last_inventory_ >= 500) {
            inventory_dirty_ = true;
            if (wakeup_) wakeup_();
        }
        return;
    }
    activity_ms_[static_cast<std::size_t>(found - devices_.begin())] = now;
    if (!activity_changed_ && wakeup_) wakeup_();
    activity_changed_ = true;
}

void InputController::begin_session(RunConfig config) {
    if (worker_.joinable()) throw std::logic_error("A MouseSplit session is already running");
    if (inventory_dirty_) refresh();
    if (config.devices.size() != devices_.size() || config.monitors.size() != monitors_.size() ||
        config.mapping.size() != devices_.size()) {
        throw std::invalid_argument("Device or display topology changed before session start");
    }
    for (std::size_t index = 0; index < devices_.size(); ++index) {
        if (devices_[index].handle != config.devices[index].handle ||
            devices_[index].path != config.devices[index].path ||
            config.mapping[index] >= monitors_.size()) {
            throw std::invalid_argument("Device or display topology changed before session start");
        }
    }
    for (std::size_t index = 0; index < monitors_.size(); ++index) {
        if (monitor_key(monitors_[index]) != monitor_key(config.monitors[index]) ||
            monitors_[index].refresh_hz != config.monitors[index].refresh_hz ||
            !EqualRect(&monitors_[index].bounds, &config.monitors[index].bounds)) {
            throw std::invalid_argument("Device or display topology changed before session start");
        }
    }
    if (config.mode != RunMode::observe && !diagnose_desktop().ready) {
        throw std::runtime_error("The input desktop is unavailable for this mode");
    }
    // Raw Input permits one target window per device class in this process.
    // Suspend passive capture before the worker registers its window.
    set_registration(false);
    stop_requested_ = false;
    session_done_ = false;
    session_finished_ = false;
    try {
        worker_ = std::thread([this, config = std::move(config)]() mutable {
            session_worker(std::move(config));
        });
    } catch (...) {
        set_registration(true);
        throw;
    }
}

void InputController::session_worker(RunConfig config) noexcept {
    try {
        session_outcome_ = run_session(config, stop_requested_, [this](RunEvent event) {
            log_.add(std::move(event));
        });
    } catch (...) {
        session_outcome_ = 1;
        try {
            RunEvent failure;
            failure.kind = EventKind::error;
            failure.message = L"Unexpected session worker failure";
            log_.add(std::move(failure));
        } catch (...) {
            // Recovery must not depend on the diagnostic buffer accepting events.
        }
    }
    session_done_ = true;
    if (window_) PostMessageW(window_, worker_finished_message, 0, 0);
}

LRESULT CALLBACK InputController::window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) noexcept {
    if (message == WM_NCCREATE) {
        const auto& creation = *reinterpret_cast<const CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(creation.lpCreateParams));
    }
    auto* self = reinterpret_cast<InputController*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, wp, lp);
    try {
        switch (message) {
        case WM_INPUT:
            if (self->watching_) {
                RAWINPUT packet{};
                if (read_mouse_input(reinterpret_cast<HRAWINPUT>(lp), packet)) {
                    self->accept_mouse_event(packet.header.hDevice, packet.data.mouse, GetTickCount64());
                }
            }
            return DefWindowProcW(window, message, wp, lp);
        case WM_INPUT_DEVICE_CHANGE:
            if (self->watching_) {
                if (wp == GIDC_REMOVAL) self->pending_activity_.erase(reinterpret_cast<HANDLE>(lp));
                self->inventory_dirty_ = true;
                if (self->wakeup_) self->wakeup_();
            }
            return 0;
        case WM_DISPLAYCHANGE:
            self->inventory_dirty_ = true;
            if (self->wakeup_) self->wakeup_();
            return 0;
        case worker_finished_message:
            if (self->wakeup_) self->wakeup_();
            return 0;
        }
    } catch (...) {
        self->inventory_dirty_ = true;
    }
    return DefWindowProcW(window, message, wp, lp);
}

} // namespace ms
