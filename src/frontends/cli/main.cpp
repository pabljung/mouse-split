#ifdef MOUSESPLIT_CLI

#include "platform/win32/session.hpp"
#include "replay.hpp"

#include <windows.h>

#include <atomic>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::atomic_bool stop_requested{false};

BOOL WINAPI console_handler(DWORD signal) {
    if (signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT) {
        stop_requested = true;
        return TRUE;
    }
    return FALSE;
}

unsigned positive_number(const std::wstring& text) {
    if (text.empty() || text.find_first_not_of(L"0123456789") != std::wstring::npos) {
        throw std::invalid_argument("Expected a positive integer");
    }
    const auto value = std::stoul(text);
    if (value == 0 || value > (std::numeric_limits<unsigned>::max)()) {
        throw std::invalid_argument("Integer outside the supported range");
    }
    return static_cast<unsigned>(value);
}

void inventory(const std::vector<ms::Device>& devices, const std::vector<ms::Monitor>& monitors,
               bool details) {
    std::wprintf(L"%zu Raw Input mouse collections, %zu desktop monitors\n",
                 devices.size(), monitors.size());
    for (std::size_t index = 0; index < devices.size(); ++index) {
        const auto& device = devices[index];
        std::wprintf(L"  Mouse %zu: %u buttons, reported rate %u/s, horizontal wheel %ls\n",
                     index + 1, device.buttons, device.sample_rate,
                     device.horizontal_wheel ? L"yes" : L"no");
        if (details) {
            std::wprintf(L"    %ls\n", device.path.c_str());
        }
    }
    for (std::size_t index = 0; index < monitors.size(); ++index) {
        const auto& monitor = monitors[index];
        const auto& bounds = monitor.bounds;
        std::wprintf(L"  Display %zu: %ls [%ld,%ld -> %ld,%ld)%ls\n",
                     index + 1, monitor.name.c_str(), bounds.left, bounds.top,
                     bounds.right, bounds.bottom, monitor.primary ? L" primary" : L"");
        if (monitor.refresh_hz) std::wprintf(L"    Refresh: %u Hz\n", monitor.refresh_hz);
    }
}

void print_help() {
    std::puts("MouseSplit diagnostic CLI\n"
              "  --desktop\n"
              "  --inventory [--details]\n"
              "  --observe [--map MOUSE:DISPLAY ...] [--seconds 30] [--trace FILE]\n"
              "  --replay FILE\n"
              "  --suppression --map ... [--seconds 5]\n"
              "  --switched --map ... [--seconds 30]\n"
              "  Ctrl+Alt+F10 or Ctrl+C stops. Active tests are experimental.");
}

ms::Bounds rect_bounds(const RECT& rect) {
    return {rect.left, rect.top, rect.right, rect.bottom};
}

std::vector<ms::TraceRecord> trace_header(const ms::RunConfig& config) {
    if (config.monitors.empty() || config.devices.empty()) {
        throw std::invalid_argument("Trace capture needs at least one mouse collection and display");
    }
    ms::TraceRecord desktop;
    desktop.kind = ms::TraceKind::desktop;
    desktop.bounds = desktop.primary = rect_bounds(config.monitors.front().bounds);
    for (const auto& monitor : config.monitors) {
        const auto bounds = rect_bounds(monitor.bounds);
        desktop.bounds.left = std::min(desktop.bounds.left, bounds.left);
        desktop.bounds.top = std::min(desktop.bounds.top, bounds.top);
        desktop.bounds.right = std::max(desktop.bounds.right, bounds.right);
        desktop.bounds.bottom = std::max(desktop.bounds.bottom, bounds.bottom);
        if (monitor.primary) desktop.primary = bounds;
    }
    std::vector<ms::TraceRecord> header{desktop};
    for (const auto mapping : config.mapping) {
        ms::TraceRecord device;
        device.kind = ms::TraceKind::bounds;
        device.device = header.size() - 1;
        device.bounds = rect_bounds(config.monitors.at(mapping).bounds);
        header.push_back(device);
    }
    return header;
}

int replay_file(const std::filesystem::path& path) {
    if (std::filesystem::file_size(path) > 128 * 1024 * 1024) {
        throw std::invalid_argument("Replay file exceeds the 128 MiB limit");
    }
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open replay file");
    const auto trace = ms::parse_trace(input);
    if (trace.empty() || trace.front().kind != ms::TraceKind::desktop ||
        trace.front().time_us != 0) {
        throw std::invalid_argument("Expected a time-zero desktop record and device bounds");
    }
    std::vector<ms::ModelDevice> devices;
    auto current = trace.begin() + 1;
    while (current != trace.end() && current->kind == ms::TraceKind::bounds &&
           current->time_us == 0 && current->device == devices.size()) {
        devices.push_back({current->bounds});
        ++current;
    }
    if (devices.empty()) throw std::invalid_argument("Replay trace is missing the initial device bounds");
    ms::ReplayEngine engine(std::move(devices), trace.front().bounds, trace.front().primary);
    for (; current != trace.end(); ++current) engine.apply(*current);
    const auto& stats = engine.stats();
    std::printf("Replay only: accepted=%llu duplicate=%llu out-of-order=%llu "
                "disconnected=%llu modeled-submitted=%llu contention=%llu "
                "faults=%llu release-attempts=%llu digest=%016llx\n",
                stats.accepted, stats.duplicate, stats.out_of_order, stats.disconnected,
                stats.submitted, stats.contention, stats.fault_events, stats.release_attempts,
                stats.digest);
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && std::wstring(argv[1]) == L"--help") {
        print_help();
        return 0;
    }
    if (argc == 2 && std::wstring(argv[1]) == L"--desktop") {
        const auto status = ms::diagnose_desktop();
        std::wprintf(L"%ls\n", status.description.c_str());
        return status.ready ? 0 : 1;
    }
    try {
        if (argc == 3 && std::wstring(argv[1]) == L"--replay") {
            return replay_file(argv[2]);
        }
        ms::RunConfig config;
        std::filesystem::path trace_path;
        bool run = false;
        bool details = false;
        if (argc > 1) {
            const std::wstring mode(argv[1]);
            run = mode != L"--inventory";
            if (mode == L"--observe") {
                config.mode = ms::RunMode::observe;
            } else if (mode == L"--suppression") {
                config.mode = ms::RunMode::suppression;
                config.seconds = 5;
            } else if (mode == L"--switched") {
                config.mode = ms::RunMode::switched;
            } else if (mode != L"--inventory") {
                throw std::invalid_argument("Unknown mode");
            }
        }
        config.devices = ms::enumerate_mice();
        config.monitors = ms::enumerate_monitors();
        config.mapping.resize(config.devices.size());
        for (std::size_t index = 0; index < config.mapping.size() && !config.monitors.empty(); ++index) {
            config.mapping[index] = index % config.monitors.size();
        }
        std::vector<bool> mapped(config.devices.size(), false);
        for (int index = 2; index < argc; ++index) {
            const std::wstring option(argv[index]);
            if (option == L"--details" && !run) {
                details = true;
            } else if (option == L"--seconds" && run && index + 1 < argc) {
                config.seconds = positive_number(argv[++index]);
            } else if (option == L"--trace" && run && config.mode == ms::RunMode::observe &&
                       trace_path.empty() && index + 1 < argc) {
                trace_path = argv[++index];
                if (trace_path.empty()) throw std::invalid_argument("Trace path is empty");
            } else if (option == L"--map" && run && index + 1 < argc) {
                const std::wstring mapping(argv[++index]);
                const auto split = mapping.find(L':');
                if (split == std::wstring::npos) {
                    throw std::invalid_argument("Use MOUSE:DISPLAY for --map");
                }
                const auto mouse = positive_number(mapping.substr(0, split));
                const auto display = positive_number(mapping.substr(split + 1));
                if (mouse > config.devices.size() || display > config.monitors.size() ||
                    mapped[mouse - 1]) {
                    throw std::invalid_argument("Invalid or duplicate mouse/display mapping");
                }
                mapped[mouse - 1] = true;
                config.mapping[mouse - 1] = display - 1;
            } else {
                throw std::invalid_argument("Invalid option");
            }
        }
        if (run && config.mode != ms::RunMode::observe) {
            for (const bool assignment : mapped) {
                if (!assignment) {
                    throw std::invalid_argument("Map every mouse collection for an active test");
                }
            }
        }
        inventory(config.devices, config.monitors, details);
        if (!run) {
            return 0;
        }
        constexpr std::size_t max_trace_samples = 250000;
        std::vector<ms::TraceRecord> trace;
        bool truncated = false;
        std::function<void(ms::InputSample)> record;
        if (!trace_path.empty()) {
            trace = trace_header(config);
            trace.reserve(trace.size() + max_trace_samples);
            const auto limit = trace.size() + max_trace_samples;
            record = [&trace, &truncated, limit](ms::InputSample sample) {
                if (trace.size() >= limit) {
                    truncated = true;
                    return;
                }
                ms::TraceRecord event;
                event.kind = ms::TraceKind::sample;
                event.time_us = sample.time_us;
                event.sample = sample;
                trace.push_back(event);
            };
        }
        if (!SetConsoleCtrlHandler(console_handler, TRUE)) {
            throw std::runtime_error("Cannot install console stop handler");
        }
        const int result = ms::run_session(config, stop_requested, [](ms::RunEvent event) {
            if (event.kind == ms::EventKind::started) {
                std::wprintf(L"Session started. Ctrl+Alt+F10 or Ctrl+C stops.\n");
            } else if (event.kind == ms::EventKind::hooks) {
                std::wprintf(L"%ls blocked=%llu own=%llu foreign=%llu overlay-peak=%.3fms send-peak=%.3fms\n",
                             event.message.c_str(), event.blocked,
                             event.acknowledged, event.foreign, event.peak_overlay_ms, event.peak_send_ms);
            } else if (event.kind == ms::EventKind::stopped) {
                std::wprintf(L"Stopped: %ls. Hook blocked=%llu own=%llu foreign=%llu.\n",
                             event.message.c_str(), event.blocked,
                             event.acknowledged, event.foreign);
            } else if (event.kind == ms::EventKind::error) {
                std::fwprintf(stderr, L"MouseSplit: %ls\n", event.message.c_str());
            } else {
                return;
            }
            std::fflush(stdout);
        }, record);
        SetConsoleCtrlHandler(console_handler, FALSE);
        if (!trace_path.empty()) {
            std::ofstream output(trace_path, std::ios::out | std::ios::trunc);
            output.exceptions(std::ios::badbit | std::ios::failbit);
            if (truncated) output << "# TRUNCATED: capture reached 250000 samples\n";
            if (result != 0) output << "# INCOMPLETE: session terminated with an error\n";
            ms::write_trace(output, trace);
            output.close();
            if (truncated) {
                std::fwprintf(stderr, L"Capture truncated at %zu samples.\n", max_trace_samples);
                return 2;
            }
        }
        return result;
    } catch (const std::exception& exception) {
        std::fprintf(stderr, "MouseSplit: %s\n", exception.what());
        return 1;
    }
}

#endif
