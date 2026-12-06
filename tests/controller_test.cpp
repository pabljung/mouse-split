#include "application/controller.hpp"
#include "platform/win32/interceptor.hpp"

#include <windows.h>

#include <cstdio>
#include <stdexcept>

namespace {

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool passive_window_registered(HWND window) {
    RAWINPUTDEVICE registered{};
    UINT count = 1;
    return GetRegisteredRawInputDevices(&registered, &count, sizeof(registered)) == 1 &&
           registered.usUsagePage == 1 && registered.usUsage == 2 &&
           registered.hwndTarget == window && (registered.dwFlags & RIDEV_INPUTSINK) != 0;
}

} // namespace

int main() {
    try {
        ms::InputController controller(GetModuleHandleW(nullptr));
        controller.start();
        check(controller.watching() && passive_window_registered(controller.passive_window()),
              "Passive Raw Input registration failed");

        const auto count = controller.devices().size();
        const auto number = count ? controller.device_numbers().front() : 0;
        if (count >= 2) {
            const auto now = GetTickCount64();
            const auto first_before = controller.activity_ms()[0];
            RAWMOUSE motion{};
            motion.lLastX = 3;
            controller.accept_mouse_event(controller.devices()[1].handle, motion, now);
            check(controller.activity_ms()[0] == first_before && controller.activity_ms()[1] == now,
                  "A physical source was assigned to the wrong device");
            motion.ulExtraInformation = ms::injected_marker;
            controller.accept_mouse_event(controller.devices()[0].handle, motion, now);
            check(controller.activity_ms()[0] == first_before, "Own injected event affected a device");
        }
        controller.refresh();
        check(!count || controller.device_numbers().front() == number,
              "Device identity changed across refresh");

        controller.suspend();
        check(!controller.watching() && !passive_window_registered(controller.passive_window()),
              "Passive Raw Input survived suspension");
        controller.resume();
        check(passive_window_registered(controller.passive_window()),
              "Passive Raw Input did not resume");

        if (count && !controller.monitors().empty()) {
            ms::RunConfig config;
            config.mode = ms::RunMode::observe;
            config.seconds = 1;
            config.devices = controller.devices();
            config.monitors = controller.monitors();
            config.tuning.resize(count);
            for (std::size_t index = 0; index < count; ++index) {
                config.mapping.push_back(index % config.monitors.size());
            }
            controller.begin_session(std::move(config));
            controller.request_stop();
            const auto deadline = GetTickCount64() + 4000;
            bool finished = false;
            while (GetTickCount64() < deadline) {
                MSG message{};
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                    DispatchMessageW(&message);
                }
                controller.poll();
                if (controller.take_session_finished()) {
                    finished = true;
                    break;
                }
                Sleep(10);
            }
            check(finished && !controller.session_running() && controller.session_outcome() == 0,
                  "Observation session did not stop cleanly");
            check(passive_window_registered(controller.passive_window()),
                  "Passive Raw Input was not restored after session");
        }
        std::puts("Controller lifecycle tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Controller test failed: %s\n", error.what());
        return 1;
    }
}
