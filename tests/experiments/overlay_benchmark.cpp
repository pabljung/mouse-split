// Synthetic cursor-presentation benchmark. Never captures or injects input.
// Build against either the saved baseline overlay.cpp or the current overlay.cpp.
#ifdef BASELINE_OVERLAY
#include "../../build/measurement-baseline/overlay.hpp"
#else
#include "../../src/platform/win32/overlay.hpp"
#endif
#include "../../src/platform/win32/presentation_clock.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace {

std::int64_t qpc() {
    LARGE_INTEGER value{};
    QueryPerformanceCounter(&value);
    return value.QuadPart;
}

double milliseconds(std::int64_t ticks, std::int64_t frequency) {
    return 1000.0 * static_cast<double>(ticks) / static_cast<double>(frequency);
}

double percentile(std::vector<double> values, double fraction) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const auto index = static_cast<std::size_t>(std::ceil(fraction * values.size())) - 1;
    return values[(std::min)(index, values.size() - 1)];
}

double cpu_ms(HANDLE handle, bool process) {
    FILETIME created{}, exited{}, kernel{}, user{};
    const bool success = process
        ? GetProcessTimes(handle, &created, &exited, &kernel, &user) != 0
        : GetThreadTimes(handle, &created, &exited, &kernel, &user) != 0;
    if (!success) {
        throw std::runtime_error("GetProcessTimes/GetThreadTimes failed");
    }
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel.dwLowDateTime;
    k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime;
    u.HighPart = user.dwHighDateTime;
    return static_cast<double>(k.QuadPart + u.QuadPart) / 10000.0;
}

void pump_messages() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void pump_paint() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, WM_PAINT, WM_PAINT, PM_REMOVE)) {
        DispatchMessageW(&message);
    }
}

void arm_timer(HANDLE timer, std::int64_t due, std::int64_t frequency) {
    const auto remaining = (std::max)(std::int64_t{1}, due - qpc());
    const auto units = (std::max)(std::int64_t{1},
                                  (remaining * 10000000 + frequency - 1) / frequency);
    LARGE_INTEGER relative{};
    relative.QuadPart = -units;
    if (!SetWaitableTimer(timer, &relative, 0, nullptr, nullptr, FALSE)) {
        throw std::runtime_error("SetWaitableTimer failed");
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: overlay-benchmark baseline|waitable refresh_hz duration_seconds\n");
        return 2;
    }
    const bool baseline = std::strcmp(argv[1], "baseline") == 0;
    if (!baseline && std::strcmp(argv[1], "waitable") != 0) return 2;
    const int refresh_hz = std::atoi(argv[2]);
    const int duration_seconds = std::atoi(argv[3]);
    if (refresh_hz < 30 || refresh_hz > 500 || duration_seconds < 1 || duration_seconds > 60) return 2;

    try {
        LARGE_INTEGER frequency_value{};
        QueryPerformanceFrequency(&frequency_value);
        const auto frequency = frequency_value.QuadPart;
        const auto period = ms::presentation_period(frequency,
                                                     static_cast<unsigned>(refresh_hz));
        // Keep the window far outside the virtual desktop. The benchmark still
        // measures actual Overlay::show/SetWindowPos calls, but no visible cursor.
        const int offscreen_x = GetSystemMetrics(SM_XVIRTUALSCREEN) +
                                GetSystemMetrics(SM_CXVIRTUALSCREEN) + 10000;
        const int offscreen_y = GetSystemMetrics(SM_YVIRTUALSCREEN) +
                                GetSystemMetrics(SM_CYVIRTUALSCREEN) + 10000;
        const RECT bounds{offscreen_x, offscreen_y, offscreen_x + 512, offscreen_y + 512};
        ms::Overlay overlay(GetModuleHandleW(nullptr), 0x44C0FF);
        HANDLE timer = nullptr;
        if (baseline) {
            if (!SetTimer(nullptr, 1, 16, nullptr)) throw std::runtime_error("SetTimer failed");
        } else {
            timer = CreateWaitableTimerExW(nullptr, nullptr,
                                           CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                           TIMER_MODIFY_STATE | SYNCHRONIZE);
            if (!timer) throw std::runtime_error("high resolution waitable timer unavailable");
        }

        std::vector<std::int64_t> submissions;
        std::vector<double> show_ms;
        const auto start = qpc();
        const auto finish = start + duration_seconds * frequency;
        const auto thread_cpu_start = cpu_ms(GetCurrentThread(), false);
        const auto process_cpu_start = cpu_ms(GetCurrentProcess(), true);
        auto next_due = start;
        while (qpc() < finish) {
            if (baseline) {
                MSG message{};
                if (GetMessageW(&message, nullptr, 0, 0) <= 0) break;
                if (message.message != WM_TIMER) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                    continue;
                }
            } else {
                arm_timer(timer, next_due, frequency);
                for (;;) {
                    const DWORD result = MsgWaitForMultipleObjectsEx(
                        1, &timer, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                    if (result == WAIT_OBJECT_0) break;
                    if (result == WAIT_OBJECT_0 + 1) {
                        pump_messages();
                        continue;
                    }
                    throw std::runtime_error("MsgWaitForMultipleObjectsEx failed");
                }
            }
            const auto submitted_at = qpc();
            const int position_index = static_cast<int>(submissions.size() % 480);
            overlay.show({offscreen_x + 16 + position_index,
                          offscreen_y + 16 + position_index}, bounds);
            const auto completed_at = qpc();
            submissions.push_back(submitted_at);
            show_ms.push_back(milliseconds(completed_at - submitted_at, frequency));
            pump_paint();
            if (!baseline) next_due = ms::presentation_due(qpc(), submitted_at, period);
        }
        const auto thread_cpu_end = cpu_ms(GetCurrentThread(), false);
        const auto process_cpu_end = cpu_ms(GetCurrentProcess(), true);
        const auto ended = qpc();
        if (baseline) KillTimer(nullptr, 1);
        else CloseHandle(timer);
        overlay.hide();

        std::vector<double> intervals;
        for (std::size_t i = 1; i < submissions.size(); ++i) {
            intervals.push_back(milliseconds(submissions[i] - submissions[i - 1], frequency));
        }
        // These are modeled delays from periodic synthetic 1000 Hz packet times
        // to the next API submission. No Raw Input packet or displayed frame is measured.
        std::vector<double> modeled_latency;
        if (!submissions.empty()) {
            const auto packet_period = (frequency + 999) / 1000;
            std::size_t cursor = 0;
            for (auto packet = start; packet <= submissions.back(); packet += packet_period) {
                while (cursor < submissions.size() && submissions[cursor] < packet) ++cursor;
                if (cursor == submissions.size()) break;
                modeled_latency.push_back(milliseconds(submissions[cursor] - packet, frequency));
            }
        }
        const double duration_ms = milliseconds(ended - start, frequency);
        const double thread_used_ms = thread_cpu_end - thread_cpu_start;
        const double process_used_ms = process_cpu_end - process_cpu_start;
        PROCESS_MEMORY_COUNTERS_EX memory{};
        memory.cb = sizeof(memory);
        if (!GetProcessMemoryInfo(GetCurrentProcess(),
                                  reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                  sizeof(memory))) {
            throw std::runtime_error("GetProcessMemoryInfo failed");
        }
        std::printf("mode,hz,seconds,submissions,submit_per_s,interval_p50_ms,interval_p95_ms,interval_max_ms,show_p50_ms,show_p95_ms,modeled_1khz_p50_ms,modeled_1khz_p95_ms,modeled_1khz_max_ms,thread_cpu_ms,thread_cpu_pct,process_cpu_ms,process_cpu_pct,private_kib,working_set_kib\n");
        std::printf("%s,%d,%.3f,%zu,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.2f,%zu,%zu\n",
                    baseline ? "baseline" : "waitable", refresh_hz, duration_ms / 1000.0,
                    submissions.size(), submissions.size() * 1000.0 / duration_ms,
                    percentile(intervals, .5), percentile(intervals, .95),
                    percentile(intervals, 1.0), percentile(show_ms, .5),
                    percentile(show_ms, .95), percentile(modeled_latency, .5),
                    percentile(modeled_latency, .95), percentile(modeled_latency, 1.0),
                    thread_used_ms, thread_used_ms / duration_ms * 100.0,
                    process_used_ms, process_used_ms / duration_ms * 100.0,
                    static_cast<std::size_t>(memory.PrivateUsage / 1024),
                    static_cast<std::size_t>(memory.WorkingSetSize / 1024));
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "benchmark error: %s (Win32 %lu)\n", error.what(), GetLastError());
        return 1;
    }
}
