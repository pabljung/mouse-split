#include "../src/diagnostic_log.hpp"
#include "../src/preferences.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

void expect(bool value, const char* description) {
    if (!value) throw std::runtime_error(description);
}

void preferences() {
    const std::filesystem::path path = L"platform-prefs.test.txt";
    ms::Preferences settings;
    settings.theme = ms::Theme::dark;
    settings.profiles.push_back({L"Trabalho \"2\"", {}});
    settings.selected = 1;
    settings.profiles[1].devices[L"\\\\?\\HID#ABC"] =
        {L"Mouse Canhoto Á", L"tela-negativa", {1750, true, 0x112233}};
    ms::save_preferences(path, settings);
    auto loaded = ms::load_preferences(path);
    expect(loaded.selected == 1 && loaded.theme == ms::Theme::dark &&
           loaded.profiles[1].name == L"Trabalho \"2\"", "profile round-trip");
    const auto& device = loaded.profiles[1].devices.at(L"\\\\?\\HID#ABC");
    expect(device.name == L"Mouse Canhoto Á" && device.monitor == L"tela-negativa" &&
           device.tuning.sensitivity_milli == 1750 && device.tuning.swap_buttons &&
           device.tuning.color == 0x112233, "device round-trip");

    settings.profiles[1].devices.begin()->second.tuning.sensitivity_milli = 0;
    bool rejected = false;
    try {
        ms::save_preferences(path, settings);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    expect(rejected, "invalid tuning was rejected");
    expect(ms::load_preferences(path).profiles[1].devices.begin()->second.tuning.sensitivity_milli ==
           1750, "failed save preserved the previous version");
    settings.selected = 0;
    settings.profiles.pop_back();
    ms::save_preferences(path, settings);
    expect(ms::load_preferences(path).profiles.size() == 1, "replace existing preferences");
    std::filesystem::remove(path);
}

void diagnostic_concurrency() {
    using Clock = std::chrono::steady_clock;
    constexpr std::uint64_t total = 240000;
    ms::DiagnosticLog log;
    std::atomic_bool finished{false};
    std::vector<double> write_us;
    write_us.reserve(total / 32);
    const auto start = Clock::now();
    std::thread writer([&] {
        for (std::uint64_t index = 1; index <= total; ++index) {
            ms::RunEvent event;
            event.kind = ms::EventKind::packet;
            event.time_ms = index;
            event.device = static_cast<std::size_t>(index % 3);
            event.raw_movement = true;
            if (index % 32 == 0) {
                const auto before = Clock::now();
                log.add(std::move(event));
                write_us.push_back(std::chrono::duration<double, std::micro>(Clock::now() - before).count());
            } else {
                log.add(std::move(event));
            }
        }
        finished = true;
    });
    std::uint64_t next = 0;
    std::uint64_t missed = 0;
    bool ordered = true;
    do {
        const auto snapshot = log.read(next);
        missed += snapshot.first - next;
        auto sequence = snapshot.first;
        for (const auto& event : snapshot.events) {
            ordered = ordered && event.time_ms == ++sequence;
        }
        ordered = ordered && sequence == snapshot.next;
        next = snapshot.next;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (!finished || next < total);
    writer.join();

    const auto retained = log.read(0);
    expect(ordered && next == total, "diagnostic snapshots remain consistent under concurrency");
    expect(retained.first > 0 && retained.next == total &&
           retained.events.front().time_ms == retained.first + 1, "bounded log discloses retention");
    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::sort(write_us.begin(), write_us.end());
    const auto p95 = write_us[write_us.size() * 95 / 100];
    std::cout << "Diagnostic benchmark " << total << " events / " << elapsed
              << " ms, add p95 " << p95 << " us, " << missed << " overwritten before read\n";
}

void stop_during_queue_traffic() {
    using Clock = std::chrono::steady_clock;
    ms::RunConfig config;
    config.seconds = 3;
    config.devices = ms::enumerate_mice();
    config.monitors = ms::enumerate_monitors();
    if (config.devices.empty() || config.monitors.empty()) {
        std::cout << "Queue test skipped because no mouse or display was enumerated.\n";
        return;
    }
    config.mapping.resize(config.devices.size());
    std::atomic_bool stop{false};
    std::promise<DWORD> started;
    auto ready = started.get_future();
    int exit_code = 1;
    std::thread session([&] {
        exit_code = ms::run_session(config, stop, [&](const ms::RunEvent& event) {
            if (event.kind == ms::EventKind::started) started.set_value(GetCurrentThreadId());
        });
    });
    if (ready.wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
        stop = true;
        session.join();
        throw std::runtime_error("Observation queue could not start");
    }
    const auto thread = ready.get();
    std::atomic_bool done{false};
    std::atomic_uint messages{0};
    std::thread flood([&] {
        while (!done) {
            if (PostThreadMessageW(thread, WM_APP + 10, 0, 0)) {
                ++messages;
            } else {
                std::this_thread::yield();
            }
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    const auto started_stop = Clock::now();
    stop = true;
    session.join();
    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - started_stop).count();
    done = true;
    flood.join();
    expect(exit_code == 0 && messages > 0 && elapsed < 1500,
           "observation stopped during posted queue traffic");
    std::cout << "Posted queue traffic: " << messages.load()
              << " messages; stop completed in " << elapsed << " ms.\n";
}

}  // namespace

int main() {
    try {
        preferences();
        diagnostic_concurrency();
        stop_during_queue_traffic();
        std::cout << "Platform tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
