#pragma once

#include "core/engine.hpp"
#include "core/input_model.hpp"
#include "inventory.hpp"
#include "preferences.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ms {

enum class RunMode { observe, suppression, switched };
enum class EventKind { started, packet, hooks, stopped, error, native_position, step_marker, mapped_position };
enum class Disposition { observed, submitted, discarded, ignored };

inline constexpr std::size_t no_device = static_cast<std::size_t>(-1);

struct RunEvent {
    EventKind kind{};
    std::uint64_t time_ms = 0;
    std::size_t device = no_device;
    Point position{};
    MouseFrame frame{};
    Disposition disposition = Disposition::observed;
    unsigned submitted = 0;
    std::uint64_t blocked = 0;
    std::uint64_t acknowledged = 0;
    std::uint64_t foreign = 0;
    std::wstring message;
    std::uint64_t blocked_movement = 0;
    std::uint64_t blocked_button = 0;
    std::uint64_t blocked_wheel = 0;
    bool raw_movement = false;
    double peak_overlay_ms = 0;
    double peak_send_ms = 0;
    std::uint64_t visual_submissions = 0;
    double mean_overlay_ms = 0;
};

struct CursorIdentity {
    std::wstring name;
    bool show_name = false;
    CursorAppearance appearance;
};

struct RunConfig {
    RunMode mode = RunMode::observe;
    unsigned seconds = 30;
    std::vector<Device> devices;
    std::vector<Monitor> monitors;
    // Home/seed screen per device. Empty allowed_monitors preserves single-screen CLI/replay use.
    std::vector<std::size_t> mapping;
    std::vector<DeviceTuning> tuning;
    std::vector<std::vector<std::size_t>> allowed_monitors;
    std::vector<CursorIdentity> identities;
};

// Start one session at a time. Invoke on a worker thread with its own message
// loop. Request emergency stop by setting stop=true. Sink runs on that worker.
int run_session(const RunConfig& config, std::atomic_bool& stop,
                const std::function<void(RunEvent)>& sink,
                const std::function<void(InputSample)>& trace = {});

struct DesktopStatus {
    bool ready = false;
    std::wstring description;
};

// Read-only. No desktop switching, privilege changes, or cursor mutation.
DesktopStatus diagnose_desktop();

}  // namespace ms
