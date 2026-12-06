#include "session.hpp"
#include "interceptor.hpp"
#include "overlay.hpp"
#include "presentation_clock.hpp"

#include <wtsapi32.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <memory>
#include <limits>
#include <stdexcept>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ms {
namespace {

constexpr wchar_t input_class[] = L"MouseSplit.Input";
constexpr ULONGLONG health_ms = 25;
constexpr ULONGLONG report_ms = 1000;
constexpr ULONGLONG echo_timeout_ms = 250;
constexpr auto no_presentation = (std::numeric_limits<LONGLONG>::max)();
[[noreturn]] void windows_error(const char* name) {
    const DWORD error = GetLastError();
    throw std::system_error(static_cast<int>(error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : error),
                            std::system_category(), name);
}

Bounds bounds_of(const RECT& rect) {
    return {rect.left, rect.top, rect.right, rect.bottom};
}

Bounds virtual_bounds(const std::vector<Monitor>& monitors) {
    Bounds desktop = bounds_of(monitors.front().bounds);
    for (const auto& monitor : monitors) {
        const auto& rect = monitor.bounds;
        desktop.left = (std::min)(desktop.left, static_cast<int>(rect.left));
        desktop.top = (std::min)(desktop.top, static_cast<int>(rect.top));
        desktop.right = (std::max)(desktop.right, static_cast<int>(rect.right));
        desktop.bottom = (std::max)(desktop.bottom, static_cast<int>(rect.bottom));
    }
    return desktop;
}

constexpr std::array<USHORT, button_count> raw_down{
    RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_DOWN,
    RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_5_DOWN};
constexpr std::array<USHORT, button_count> raw_up{
    RI_MOUSE_LEFT_BUTTON_UP, RI_MOUSE_RIGHT_BUTTON_UP, RI_MOUSE_MIDDLE_BUTTON_UP,
    RI_MOUSE_BUTTON_4_UP, RI_MOUSE_BUTTON_5_UP};
constexpr std::array<DWORD, button_count> input_down{
    MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN,
    MOUSEEVENTF_XDOWN, MOUSEEVENTF_XDOWN};
constexpr std::array<DWORD, button_count> input_up{
    MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP,
    MOUSEEVENTF_XUP, MOUSEEVENTF_XUP};

InputSample sample_of(std::size_t device, const RAWMOUSE& mouse) {
    InputSample sample;
    sample.device = device;
    sample.absolute = (mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0;
    sample.virtual_desktop = (mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
    sample.motion = {mouse.lLastX, mouse.lLastY};
    for (unsigned index = 0; index < button_count; ++index) {
        if (mouse.usButtonFlags & raw_down[index]) {
            sample.down |= 1u << index;
        }
        if (mouse.usButtonFlags & raw_up[index]) {
            sample.up |= 1u << index;
        }
    }
    const auto wheel = static_cast<int>(static_cast<SHORT>(mouse.usButtonData));
    if (mouse.usButtonFlags & RI_MOUSE_WHEEL) {
        sample.wheel = wheel;
    }
    if (mouse.usButtonFlags & RI_MOUSE_HWHEEL) {
        sample.horizontal_wheel = wheel;
    }
    return sample;
}

INPUT input_of(Action action, Point normalized) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwExtraInfo = injected_marker;
    switch (action.kind) {
    case ActionKind::move:
        input.mi.dx = normalized.x;
        input.mi.dy = normalized.y;
        input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        break;
    case ActionKind::down:
    case ActionKind::up: {
        const auto index = static_cast<unsigned>(action.button);
        input.mi.dwFlags = action.kind == ActionKind::down ? input_down[index] : input_up[index];
        if (action.button == Button::x1 || action.button == Button::x2) {
            input.mi.mouseData = action.button == Button::x1 ? XBUTTON1 : XBUTTON2;
        }
        break;
    }
    case ActionKind::wheel:
    case ActionKind::horizontal_wheel:
        input.mi.mouseData = static_cast<DWORD>(action.delta);
        input.mi.dwFlags = action.kind == ActionKind::wheel ? MOUSEEVENTF_WHEEL : MOUSEEVENTF_HWHEEL;
        break;
    }
    return input;
}

struct CursorState {
    std::unique_ptr<Overlay> overlay;
    std::size_t monitor;
    bool visible = false;
    LONGLONG dirty_since = 0;
    LONGLONG last_present = 0;
    LONGLONG due = 0;
    HCURSOR observed_shape = nullptr;
    Point observed_position{};
    bool click_highlight = false;
    unsigned buttons = 0;
    LONGLONG pulse_until = 0;
};

LONGLONG clock_ticks() {
    LARGE_INTEGER current{};
    QueryPerformanceCounter(&current);
    return current.QuadPart;
}

class Session {
public:
    Session(const RunConfig& options, std::atomic_bool& interrupted,
            const std::function<void(RunEvent)>& sink,
            const std::function<void(InputSample)>& trace)
        : options_(options), monitors_(options.monitors), interrupted_(interrupted),
          sink_(sink), trace_(trace) {
        const auto& devices = options_.devices;
        const auto& monitors = monitors_;
        if (devices.empty() || monitors.empty()) {
            throw std::runtime_error("The current desktop has no mouse collection or no display");
        }
        desktop_ = virtual_bounds(monitors);
        if (options_.mapping.size() != devices.size()) {
            throw std::invalid_argument("Provide a starting monitor per mouse collection");
        }
        if (!options_.tuning.empty() && options_.tuning.size() != devices.size()) {
            throw std::invalid_argument("Provide one tuning record per mouse collection");
        }
        if ((!options_.allowed_monitors.empty() && options_.allowed_monitors.size() != devices.size()) ||
            (!options_.identities.empty() && options_.identities.size() != devices.size())) {
            throw std::invalid_argument("Access and identity records must match the device inventory");
        }
        for (const auto mapping : options_.mapping) {
            if (mapping >= monitors.size()) {
                throw std::invalid_argument("A monitor assignment is outside the current inventory");
            }
        }
        if (options_.seconds == 0 ||
            options_.seconds > (options_.mode == RunMode::suppression ? 10u :
                                options_.mode == RunMode::switched ? 60u : 3600u)) {
            throw std::invalid_argument("Session duration is outside the mode limit");
        }
        if (active_mode() && devices.size() < 2) {
            throw std::invalid_argument("Active tests need at least two mouse collections");
        }

        const HINSTANCE instance = GetModuleHandleW(nullptr);
        std::vector<ModelDevice> model_devices;
        model_devices.reserve(devices.size());
        cursors_.reserve(devices.size());
        for (std::size_t index = 0; index < devices.size(); ++index) {
            const auto monitor = options_.mapping[index];
            const auto tuning = options_.tuning.empty() ? DeviceTuning{} : options_.tuning[index];
            device_id_.emplace(devices[index].handle, index);
            ModelDevice model_device{bounds_of(monitors[monitor].bounds),
                                     tuning.sensitivity_milli, tuning.swap_buttons, {}};
            if (!options_.allowed_monitors.empty()) {
                const auto& allowed = options_.allowed_monitors[index];
                if (std::find(allowed.begin(), allowed.end(), monitor) == allowed.end()) {
                    throw std::invalid_argument("The starting monitor must be authorized");
                }
                for (const auto target : allowed) {
                    if (target >= monitors.size()) {
                        throw std::invalid_argument("An authorized monitor is no longer available");
                    }
                    model_device.allowed.push_back(bounds_of(monitors[target].bounds));
                }
            }
            model_devices.push_back(std::move(model_device));
            auto overlay = std::make_unique<Overlay>(instance, cursor_color(index, tuning.color));
            bool click_highlight = false;
            if (!options_.identities.empty()) {
                const auto& identity = options_.identities[index];
                overlay->set_identity(identity.name, identity.show_name);
                overlay->set_appearance(identity.appearance);
                click_highlight = identity.appearance.click_highlight;
            }
            cursors_.push_back({std::move(overlay), monitor});
            cursors_.back().click_highlight = click_highlight;
        }
        model_.emplace(std::move(model_devices), desktop_, primary_bounds());

        if (active_mode()) {
            const auto span_x = std::int64_t{desktop_.right} - desktop_.left;
            const auto span_y = std::int64_t{desktop_.bottom} - desktop_.top;
            if (span_x > 65536 || span_y > 65536) {
                throw std::invalid_argument("Active test requires 16-bit desktop geometry");
            }
        }

        if (!QueryPerformanceFrequency(&frequency_) || frequency_.QuadPart <= 0) {
            windows_error("QueryPerformanceFrequency");
        }
        timer_.reset(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                            TIMER_MODIFY_STATE | SYNCHRONIZE));
        high_resolution_timer_ = static_cast<bool>(timer_);
        if (!timer_) timer_.reset(CreateWaitableTimerW(nullptr, FALSE, nullptr));
        if (!timer_) windows_error("CreateWaitableTimer");
        WNDCLASSW cls{};
        cls.hInstance = instance;
        cls.lpfnWndProc = window_proc;
        cls.lpszClassName = input_class;
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            windows_error("RegisterClassW");
        }
        window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, input_class, L"MouseSplit",
                                  WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
        if (!window_) {
            windows_error("CreateWindowExW");
        }
    }

    ~Session() {
        disable();
        if (wts_registered_) {
            WTSUnRegisterSessionNotification(window_);
        }
        if (raw_registered_) {
            RAWINPUTDEVICE mouse{1, 2, RIDEV_REMOVE, nullptr};
            RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
        }
        if (window_) {
            DestroyWindow(window_);
        }
    }

    int run() {
        if (active_mode() && !can_arm()) {
            throw std::runtime_error("Active test needs the input desktop, an unconfined cursor "
                                     "and all mouse buttons released");
        }

        RAWINPUTDEVICE mouse{1, 2, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, window_};
        if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse))) {
            windows_error("RegisterRawInputDevices");
        }
        raw_registered_ = true;

        if (active_mode()) {
            if (!WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION)) {
                windows_error("WTSRegisterSessionNotification");
            }
            wts_registered_ = true;
        }
        interceptor_ = std::make_unique<Interceptor>(window_, active_mode(), interrupted_, active_mode());

        // Drain stale packets before suppressing anything. The listener may announce
        // already-enumerated devices when RIDEV_DEVNOTIFY is first registered.
        MSG message{};
        const auto drain_until = GetTickCount64() + 100;
        while (!stopped_ && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT || GetTickCount64() >= drain_until) {
                stop(L"Startup queue did not settle", true);
                break;
            }
            DispatchMessageW(&message);
        }
        if (!stopped_ && interrupted_) {
            stop(L"Stopped by user before activation");
        }
        if (!stopped_) {
            started_ = GetTickCount64();
            QueryPerformanceCounter(&trace_start_);
            deadline_ = started_ + static_cast<ULONGLONG>(options_.seconds) * 1000;
            next_report_ = started_ + report_ms;
            next_desktop_check_ = started_;
            if (active_mode()) {
                if (interrupted_) {
                    stop(L"Stopped by user before activation");
                } else if (!can_arm() || !same_topology()) {
                    stop(L"Input was interrupted during startup", true);
                } else {
                    interceptor_->arm(deadline_);
                    armed_at_ = static_cast<DWORD>(GetTickCount64());
                }
            }
        }
        if (!stopped_) {
            seed_positions();
            for (std::size_t index = 0; index < cursors_.size(); ++index) update_monitor(index);
            emit({EventKind::started, GetTickCount64(), no_device, {}, {},
                  Disposition::observed, 0, 0, 0, 0, L"Session active"});
            for (std::size_t index = 0; index < cursors_.size(); ++index) {
                emit_position(index, 0);
            }
        }

        while (!stopped_) {
            const auto now = GetTickCount64();
            if (interrupted_ || now >= deadline_) {
                stop(interruption_reason());
                break;
            }
            if (now >= next_health_) {
                next_health_ = now + health_ms;
                check_health(now);
            }
            const auto ticks = clock_ticks();
            if (!stopped_ && (ticks >= hover_due_ || ticks >= overlay_due_ || ticks >= pulse_due_)) present(ticks);
            if (stopped_) break;
            if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_QUIT) {
                    stop(L"Message loop ended");
                } else {
                    DispatchMessageW(&message);
                }
                continue;
            }
            wait_for_work();
        }
        const auto hooks = interceptor_ ? interceptor_->stats() : HookStats{};
        disable();
        RunEvent finished{EventKind::stopped, GetTickCount64(), no_device, {}, {},
                          Disposition::observed, 0, hooks.blocked, hooks.injected,
                          hooks.foreign_injected, stop_reason_};
        finished.blocked_movement = hooks.blocked_movement;
        finished.blocked_button = hooks.blocked_button;
        finished.blocked_wheel = hooks.blocked_wheel;
        finished.peak_overlay_ms = peak_overlay_ms_;
        finished.peak_send_ms = peak_send_ms_;
        finished.visual_submissions = visual_submissions_;
        finished.mean_overlay_ms = mean_overlay_ms();
        emit(std::move(finished));
        return failed_ ? 1 : 0;
    }

private:
    bool switched() const {
        return options_.mode == RunMode::switched;
    }

    bool active_mode() const {
        return options_.mode != RunMode::observe;
    }

    const wchar_t* interruption_reason() const noexcept {
        if (interceptor_) {
            switch (interceptor_->cause()) {
            case EmergencyCause::hotkey:
                return L"Emergency hotkey Ctrl+Alt+F10";
            case EmergencyCause::watchdog:
                return L"Hook watchdog detected a stalled input session";
            case EmergencyCause::deadline:
                return L"Session time limit reached";
            case EmergencyCause::foreign_injection:
                return L"Foreign synthetic mouse input detected";
            case EmergencyCause::external_stop:
                return L"Stopped by user";
            case EmergencyCause::none:
                break;
            }
        }
        if (GetTickCount64() >= deadline_) {
            return L"Session time limit reached";
        }
        return interrupted_ ? L"Stopped by user" : L"Input hook became inactive";
    }

    bool can_arm() const {
        POINT position{};
        return on_input_desktop() && GetCursorPos(&position) && cursor_unconfined() &&
               !mouse_button_pressed();
    }

    bool cursor_unconfined() const {
        RECT clip{};
        return GetClipCursor(&clip) &&
               clip.left <= desktop_.left && clip.top <= desktop_.top &&
               clip.right >= desktop_.right && clip.bottom >= desktop_.bottom;
    }

    bool same_topology() const {
        const auto devices = enumerate_mice();
        const auto monitors = enumerate_monitors();
        if (devices.size() != options_.devices.size() ||
            monitors.size() != monitors_.size()) {
            return false;
        }
        for (std::size_t index = 0; index < devices.size(); ++index) {
            if (devices[index].handle != options_.devices[index].handle ||
                devices[index].path != options_.devices[index].path) {
                return false;
            }
        }
        for (std::size_t index = 0; index < monitors.size(); ++index) {
            const auto& before = monitors_[index];
            const auto& now = monitors[index];
            if (before.name != now.name || monitor_key(before) != monitor_key(now) ||
                before.primary != now.primary || before.refresh_hz != now.refresh_hz ||
                !EqualRect(&before.bounds, &now.bounds)) {
                return false;
            }
        }
        return true;
    }

    void emit(RunEvent event) const {
        sink_(std::move(event));
    }

    void emit_packet(std::size_t device, Point position, MouseFrame frame,
                     Disposition disposition, bool raw_movement,
                     unsigned submitted = 0, const wchar_t* message = L"") const {
        RunEvent event{EventKind::packet, GetTickCount64(), device, position, frame,
                       disposition, submitted, 0, 0, 0, message};
        event.raw_movement = raw_movement;
        emit(std::move(event));
    }

    void stop(const wchar_t* reason, bool failure = false) noexcept {
        if (!stopped_) {
            if (interceptor_) {
                interceptor_->disarm();
            }
            stopped_ = true;
            failed_ = failure;
            stop_reason_ = reason;
        }
    }

    void disable() noexcept {
        if (interceptor_) {
            interceptor_->disarm();
            interceptor_.reset();
        }
        const Dispatch releases = model_->release_all();
        for (std::size_t index = 0; index < releases.count; ++index) {
            auto input = input_of(releases.actions[index], {});
            if (SendInput(1, &input, sizeof(input)) == 1) {
                Dispatch sent;
                sent.append(releases.actions[index]);
                model_->commit(0, sent, 1);
            } else {
                failed_ = true;
                // The recipient may retain button-down state. Inform the UI.
                stop_reason_ = L"Synthetic button release failed; press and release the physical button.";
            }
        }
        for (auto& cursor : cursors_) {
            cursor.overlay->hide();
        }
    }

    void seed_positions() {
        // Replay traces still begin at the documented center of each mapped display.
        if (trace_) return;
        POINT native{};
        if (!GetCursorPos(&native)) return;
        const Point position{native.x, native.y};
        const auto source = std::find_if(monitors_.begin(), monitors_.end(), [position](const Monitor& monitor) {
            return contains(bounds_of(monitor.bounds), position);
        });
        if (source != monitors_.end()) model_->seed_positions(position, bounds_of(source->bounds));
    }

    std::size_t monitor_at(Point position, std::size_t current) const {
        if (contains(bounds_of(monitors_[current].bounds), position)) return current;
        for (std::size_t index = 0; index < monitors_.size(); ++index) {
            if (contains(bounds_of(monitors_[index].bounds), position)) return index;
        }
        return current;
    }

    void update_monitor(std::size_t device) {
        auto& cursor = cursors_[device];
        cursor.monitor = monitor_at(model_->position(device), cursor.monitor);
    }

    LONGLONG period(std::size_t monitor) const {
        return presentation_period(frequency_.QuadPart, monitors_[monitor].refresh_hz);
    }

    void mark_dirty(std::size_t device, bool immediate = false) {
        auto& cursor = cursors_[device];
        const auto old_monitor = cursor.monitor;
        update_monitor(device);
        if (cursor.dirty_since && cursor.monitor == old_monitor && !immediate) return;
        const auto now = clock_ticks();
        if (!cursor.dirty_since) cursor.dirty_since = now;
        cursor.due = immediate ? now : presentation_due(now, cursor.last_present, period(cursor.monitor));
        overlay_due_ = (std::min)(overlay_due_, cursor.due);
    }

    void wait_for_work() {
        const auto ticks = clock_ticks();
        const auto elapsed_ms = GetTickCount64();
        if (elapsed_ms >= next_health_) return;
        const auto health_due = ticks + static_cast<LONGLONG>(next_health_ - elapsed_ms) *
                                       frequency_.QuadPart / 1000;
        const auto deadline = (std::min)({health_due, overlay_due_, hover_due_, pulse_due_});
        if (deadline <= ticks) return;
        LARGE_INTEGER delay{};
        const auto delta = deadline - ticks;
        delay.QuadPart = -((std::max)(LONGLONG{1},
            (delta * 10000000 + frequency_.QuadPart - 1) / frequency_.QuadPart));
        const HANDLE timer = timer_.get();
        if (!SetWaitableTimer(timer, &delay, 0, nullptr, nullptr, FALSE)) {
            windows_error("SetWaitableTimer");
        }
        // A pending input message also wakes the worker, regardless of presentation timing.
        if (MsgWaitForMultipleObjectsEx(1, &timer, INFINITE, QS_ALLINPUT,
                                       MWMO_INPUTAVAILABLE) == WAIT_FAILED) {
            windows_error("MsgWaitForMultipleObjectsEx");
        }
    }

    void remember_native_shape() {
        if (!native_device_) return;
        auto& cursor = cursors_[*native_device_];
        const auto position = model_->position(*native_device_);
        CURSORINFO info{};
        info.cbSize = sizeof(info);
        // GetCursorInfo describes the shared pointer. Cache its shape only at a matching position.
        if (GetCursorInfo(&info) && (info.flags & CURSOR_SHOWING) &&
            info.ptScreenPos.x == position.x && info.ptScreenPos.y == position.y) {
            cursor.observed_shape = info.hCursor;
            cursor.observed_position = position;
        }
    }

    void emit_position(std::size_t device, unsigned submitted) const {
        emit({EventKind::mapped_position, GetTickCount64(), device, model_->position(device), {},
              submitted ? Disposition::submitted : Disposition::observed, submitted, 0, 0, 0, {}});
    }

    void receive(LPARAM parameter) {
        if (stopped_ || started_ == 0) {
            return;
        }
        if (active_mode()) {
            // Discard the arming tick as well: its timestamp cannot order raw and
            // legacy input relative to the moment the hook became suppressive.
            const DWORD since_arm = static_cast<DWORD>(GetMessageTime()) - armed_at_;
            if (since_arm == 0 || since_arm >= 0x80000000u) {
                ++pre_arm_;
                return;
            }
        }
        RAWINPUT raw{};
        if (!read_mouse_input(reinterpret_cast<HRAWINPUT>(parameter), raw)) {
            stop(L"Unexpected Raw Input packet", true);
            return;
        }
        const auto& mouse = raw.data.mouse;
        const bool raw_movement = (mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0 ||
                                  mouse.lLastX != 0 || mouse.lLastY != 0;
        if (mouse.ulExtraInformation == injected_marker) {
            ++raw_echoes_;
            return;
        }
        // Raw Input provides the collection handle. The legacy hook has no device identity.
        const auto source = device_id_.find(raw.header.hDevice);
        if (source == device_id_.end()) {
            ++unknown_;
            if (active_mode()) {
                stop(L"Raw Input packet has no mapped device", true);
            }
            emit_packet(no_device, {}, {}, Disposition::ignored, raw_movement,
                        0, L"Unknown Raw Input source");
            return;
        }

        auto sample = sample_of(source->second, mouse);
        ++packets_;
        const auto result = model_->apply(sample);
        const auto frame = result.frame;
        auto& cursor = cursors_[source->second];
        const bool activity = raw_movement || (frame.down | frame.up) != 0 ||
                              frame.wheel != 0 || frame.horizontal_wheel != 0;
        raw_activity_ += activity ? 1u : 0u;
        const bool first_activity = activity && !cursor.visible;
        cursor.visible = cursor.visible || activity;
        if (frame.moved || first_activity) mark_dirty(sample.device);
        if (cursor.click_highlight && (frame.down | frame.up)) {
            cursor.buttons = (cursor.buttons | frame.down) & ~frame.up;
            if (frame.down) {
                cursor.pulse_until = clock_ticks() + frequency_.QuadPart * 120 / 1000;
                pulse_due_ = (std::min)(pulse_due_, cursor.pulse_until);
            }
            mark_dirty(sample.device);
        }
        if (switched()) {
            if ((mouse.usButtonFlags & RI_MOUSE_WHEEL) && (mouse.usButtonFlags & RI_MOUSE_HWHEEL)) {
                stop(L"Raw Input reports both wheel axes in a single packet", true);
                return;
            }
            forward(sample.device, result, raw_movement);
        } else {
            if (trace_) {
                LARGE_INTEGER now{};
                QueryPerformanceCounter(&now);
                const auto ticks = now.QuadPart - trace_start_.QuadPart;
                if (frequency_.QuadPart > 0 && ticks > 0) {
                    sample.time_us = static_cast<std::uint64_t>(
                        static_cast<double>(ticks) * 1000000.0 / static_cast<double>(frequency_.QuadPart));
                }
                sample.sequence = packets_;
                trace_(sample);
            }
            emit_packet(sample.device, result.position, frame,
                        Disposition::observed, raw_movement);
        }
    }

    Bounds primary_bounds() const {
        for (const auto& monitor : monitors_) {
            if (monitor.primary) {
                return bounds_of(monitor.bounds);
            }
        }
        return bounds_of(monitors_.front().bounds);
    }

    void forward(std::size_t device, const ModelResult& result, bool raw_movement) {
        if (!interceptor_->active() || interrupted_ || GetTickCount64() >= deadline_) {
            stop(interruption_reason());
            return;
        }
        const auto& dispatch = result.dispatch;
        const auto frame = result.frame;
        if (dispatch.contention) {
            ++contention_;
            emit_packet(device, result.position, frame, Disposition::discarded,
                        raw_movement, 0, L"Concurrent interaction discarded");
        }
        if (dispatch.count == 0) {
            if (!dispatch.contention) {
                if (frame.moved && model_->can_move_native(device)) {
                    pending_hover_ = device;
                    hover_due_ = presentation_due(clock_ticks(), last_native_move_,
                                                  period(cursors_[device].monitor));
                }
                emit_packet(device, result.position, frame,
                            Disposition::observed, raw_movement);
            }
            return;
        }
        pending_hover_.reset();
        hover_due_ = no_presentation;
        const auto inserted = send_dispatch(device, dispatch);
        emit_packet(device, result.position, frame,
                    inserted == dispatch.count ? Disposition::submitted : Disposition::discarded,
                    raw_movement, inserted);
    }

    unsigned send_dispatch(std::size_t device, const Dispatch& dispatch) {
        if (!on_input_desktop()) {
            stop(L"Input desktop changed", true);
            return 0;
        }
        if (!cursor_unconfined()) {
            stop(L"The Windows cursor is confined by another application", true);
            return 0;
        }
        const Point normalized = to_absolute(model_->position(device), desktop_);
        std::array<INPUT, 1 + 2 * button_count + 2> inputs{};
        for (std::size_t index = 0; index < dispatch.count; ++index) {
            inputs[index] = input_of(dispatch.actions[index], normalized);
        }
        if (!interceptor_->active() || interrupted_ || GetTickCount64() >= deadline_) {
            stop(interruption_reason());
            return 0;
        }
        LARGE_INTEGER start{};
        QueryPerformanceCounter(&start);
        if (native_device_ != device) remember_native_shape();
        const auto inserted = SendInput(static_cast<UINT>(dispatch.count), inputs.data(),
                                        sizeof(INPUT));
        if (submitted_ <= interceptor_->stats().injected) {
            wait_for_echo_since_ = GetTickCount64();
        }
        submitted_ += inserted;
        // Commit only the accepted prefix. Cleanup uses that state to release held buttons.
        model_->commit(device, dispatch, inserted);
        peak_send_ms_ = (std::max)(peak_send_ms_, elapsed_ms(start.QuadPart));
        if (inserted != dispatch.count) {
            stop(L"SendInput returned a partial or empty result", true);
        }
        if (inserted) {
            last_native_move_ = start.QuadPart;
            native_position_ = model_->position(device);
            if (native_device_ != device) {
                if (native_device_ && cursors_[*native_device_].visible) mark_dirty(*native_device_, true);
                native_device_ = device;
                mark_dirty(device, true);
            } else {
                mark_dirty(device);
            }
        }
        return inserted;
    }

    double elapsed_ms(LONGLONG start) const {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        return frequency_.QuadPart > 0
            ? 1000.0 * static_cast<double>(now.QuadPart - start) /
                  static_cast<double>(frequency_.QuadPart)
            : 0.0;
    }

    void check_health(ULONGLONG now) {
        if (now >= deadline_ || interrupted_ || (active_mode() && !interceptor_->active())) {
            stop(interruption_reason());
            return;
        }
        if (active_mode() && now >= next_desktop_check_) {
            next_desktop_check_ = now + 100;
            if (!on_input_desktop()) {
                stop(L"Input desktop changed", true);
                return;
            }
            if (!cursor_unconfined()) {
                stop(L"The Windows cursor is confined by another application", true);
                return;
            }
        }
        if (now >= next_topology_check_) {
            next_topology_check_ = now + 1000;
            if (!same_topology()) {
                stop(L"Input or display inventory changed", true);
                return;
            }
        }
        if (active_mode()) {
            const auto blocked = interceptor_->stats().blocked;
            const auto health = flow_watch_.sample(now, raw_activity_, blocked);
            if (health == InputFlowStatus::legacy_only) {
                stop(L"Mouse hook blocked input without corresponding Raw Input activity", true);
                return;
            }
            if (health == InputFlowStatus::raw_only) {
                stop(L"Raw Input continued without observed mouse hook activity", true);
                return;
            }
        }
        if (switched() && submitted_ > interceptor_->stats().injected &&
            now - wait_for_echo_since_ >= echo_timeout_ms) {
            stop(L"Tagged SendInput callbacks were not observed by the hook", true);
            return;
        }
        interceptor_->beat();
        if (now >= next_report_) {
            next_report_ = now + report_ms;
            report();
        }
    }

    void present(LONGLONG now) {
        if (now >= pulse_due_) {
            pulse_due_ = no_presentation;
            for (std::size_t index = 0; index < cursors_.size(); ++index) {
                auto& cursor = cursors_[index];
                if (!cursor.pulse_until) continue;
                if (cursor.pulse_until > now) {
                    pulse_due_ = (std::min)(pulse_due_, cursor.pulse_until);
                    continue;
                }
                cursor.pulse_until = 0;
                if (!cursor.buttons) mark_dirty(index);
            }
        }
        if (pending_hover_ && now >= hover_due_) {
            const auto device = *std::exchange(pending_hover_, std::nullopt);
            hover_due_ = no_presentation;
            Dispatch hover;
            hover.append({ActionKind::move});
            const auto inserted = send_dispatch(device, hover);
            if (inserted) emit_position(device, inserted);
            if (stopped_) return;
            now = clock_ticks();
        }
        if (now < overlay_due_) return;
        overlay_due_ = no_presentation;
        for (std::size_t index = 0; index < cursors_.size(); ++index) {
            auto& cursor = cursors_[index];
            if (!cursor.dirty_since) continue;
            if (now < cursor.due) {
                overlay_due_ = (std::min)(overlay_due_, cursor.due);
                continue;
            }
            const bool native = native_device_ == index;
            const auto position = native ? native_position_ : model_->position(index);
            const auto monitor = monitor_at(position, cursor.monitor);
            const auto known_shape = !native && position.x == cursor.observed_position.x &&
                                     position.y == cursor.observed_position.y ? cursor.observed_shape : nullptr;
            cursor.last_present = clock_ticks();
            cursor.overlay->show({position.x, position.y}, monitors_[monitor].bounds, native,
                                 known_shape, cursor.buttons != 0 || cursor.pulse_until != 0);
            const auto latency = elapsed_ms(cursor.dirty_since);
            peak_overlay_ms_ = (std::max)(peak_overlay_ms_, latency);
            total_overlay_ms_ += latency;
            ++visual_submissions_;
            cursor.dirty_since = 0;
        }
    }

    double mean_overlay_ms() const {
        return visual_submissions_ ? total_overlay_ms_ / static_cast<double>(visual_submissions_) : 0;
    }

    void report() const {
        const auto hooks = interceptor_->stats();
        std::wstringstream summary;
        summary << L"Packets=";
        summary << packets_ << L" submitted=" << submitted_ << L" discarded=" << contention_
                << L" unknown=" << unknown_ << L" pre-arm=" << pre_arm_
                << L" raw-echoes=" << raw_echoes_ << L" visual=" << visual_submissions_
                << L" mean-overlay-ms=" << mean_overlay_ms()
                << L" timer=" << (high_resolution_timer_ ? L"high-res" : L"standard");
        RunEvent report{EventKind::hooks, GetTickCount64(), no_device, {}, {},
                        Disposition::observed, 0, hooks.blocked, hooks.injected,
                        hooks.foreign_injected, summary.str()};
        report.blocked_movement = hooks.blocked_movement;
        report.blocked_button = hooks.blocked_button;
        report.blocked_wheel = hooks.blocked_wheel;
        report.peak_overlay_ms = peak_overlay_ms_;
        report.peak_send_ms = peak_send_ms_;
        report.visual_submissions = visual_submissions_;
        report.mean_overlay_ms = mean_overlay_ms();
        emit(std::move(report));
    }

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) noexcept {
        if (message == WM_NCCREATE) {
            const auto& creation = *reinterpret_cast<const CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(window, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(creation.lpCreateParams));
        }
        auto* self = reinterpret_cast<Session*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) {
            return DefWindowProcW(window, message, wp, lp);
        }
        try {
            switch (message) {
            case WM_INPUT:
                self->receive(lp);
                break;  // DefWindowProc releases foreground Raw Input resources.
            case WM_CLOSE:
                self->stop(L"Window close requested");
                return 0;
            case emergency_message:
                self->stop(self->interruption_reason());
                return 0;
            case WM_INPUT_DEVICE_CHANGE:
                if (wp != GIDC_ARRIVAL ||
                    self->device_id_.count(reinterpret_cast<HANDLE>(lp)) == 0) {
                    self->stop(L"Raw Input device topology changed");
                }
                return 0;
            case WM_DISPLAYCHANGE:
            case WM_WTSSESSION_CHANGE:
                self->stop(L"Display, device or Windows session changed");
                return 0;
            case WM_POWERBROADCAST:
                if (wp == PBT_APMSUSPEND || wp == PBT_APMRESUMEAUTOMATIC) {
                    self->stop(L"Windows power state changed");
                }
                return TRUE;
            }
        } catch (const std::exception& exception) {
            self->stop(L"Input or rendering error", true);
            try {
                self->emit({EventKind::error, GetTickCount64(), no_device, {}, {},
                            Disposition::ignored, 0, 0, 0, 0,
                            std::wstring(exception.what(),
                                         exception.what() + std::strlen(exception.what()))});
            } catch (...) {
            }
        } catch (...) {
            self->stop(L"Unexpected input failure", true);
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    const RunConfig& options_;
    const std::vector<Monitor>& monitors_;
    std::atomic_bool& interrupted_;
    const std::function<void(RunEvent)>& sink_;
    const std::function<void(InputSample)>& trace_;
    Bounds desktop_{};
    std::vector<CursorState> cursors_;
    std::optional<std::size_t> native_device_;
    std::optional<std::size_t> pending_hover_;
    Point native_position_{};
    std::unordered_map<HANDLE, std::size_t> device_id_;
    HWND window_ = nullptr;
    std::unique_ptr<void, decltype(&CloseHandle)> timer_{nullptr, &CloseHandle};
    std::unique_ptr<Interceptor> interceptor_;
    std::optional<InputModel> model_;
    bool raw_registered_ = false;
    bool wts_registered_ = false;
    bool stopped_ = false;
    bool failed_ = false;
    const wchar_t* stop_reason_ = L"Session ended";
    ULONGLONG started_ = 0;
    ULONGLONG next_health_ = 0;
    LONGLONG last_native_move_ = 0;
    LONGLONG hover_due_ = no_presentation;
    LONGLONG overlay_due_ = no_presentation;
    LONGLONG pulse_due_ = no_presentation;
    ULONGLONG deadline_ = 0;
    ULONGLONG next_report_ = 0;
    ULONGLONG next_desktop_check_ = 0;
    ULONGLONG wait_for_echo_since_ = 0;
    ULONGLONG next_topology_check_ = 0;
    DWORD armed_at_ = 0;
    LARGE_INTEGER frequency_{};
    LARGE_INTEGER trace_start_{};
    std::uint64_t submitted_ = 0;
    std::uint64_t packets_ = 0;
    std::uint64_t contention_ = 0;
    std::uint64_t raw_echoes_ = 0;
    std::uint64_t pre_arm_ = 0;
    std::uint64_t unknown_ = 0;
    std::uint64_t raw_activity_ = 0;
    InputFlowWatch flow_watch_;
    bool high_resolution_timer_ = false;
    std::uint64_t visual_submissions_ = 0;
    double total_overlay_ms_ = 0;
    double peak_overlay_ms_ = 0;
    double peak_send_ms_ = 0;
};

}  // namespace

int run_session(const RunConfig& config, std::atomic_bool& stop,
                const std::function<void(RunEvent)>& sink,
                const std::function<void(InputSample)>& trace) {
    try {
        if (trace && config.mode != RunMode::observe) {
            throw std::invalid_argument("Trace capture is only available in observation mode");
        }
        if (trace && !config.allowed_monitors.empty()) {
            throw std::invalid_argument("The current trace format requires legacy single-monitor mapping");
        }
        Session session(config, stop, sink, trace);
        return session.run();
    } catch (const std::exception& exception) {
        const std::string message = exception.what();
        sink({EventKind::error, GetTickCount64(), no_device, {}, {}, Disposition::ignored,
              0, 0, 0, 0, std::wstring(message.begin(), message.end())});
        return 1;
    }
}

}  // namespace ms
