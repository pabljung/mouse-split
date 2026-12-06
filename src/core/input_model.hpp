#pragma once

#include "engine.hpp"

#include <cstdint>
#include <vector>

namespace ms {

struct ModelDevice {
    Bounds bounds;
    int sensitivity_milli = 1000;
    bool swap_buttons = false;
    // Empty means the legacy single-monitor policy in bounds.
    std::vector<Bounds> allowed;
};

struct InputSample {
    std::size_t device = 0;
    std::uint64_t sequence = 0;
    std::uint64_t time_us = 0;
    bool absolute = false;
    bool virtual_desktop = false;
    Point motion{};
    unsigned down = 0;
    unsigned up = 0;
    int wheel = 0;
    int horizontal_wheel = 0;
};

enum class SampleStatus {
    accepted,
    duplicate,
    out_of_order,
    disconnected,
};

struct ModelResult {
    SampleStatus status = SampleStatus::accepted;
    Point position{};
    MouseFrame frame{};
    Dispatch dispatch{};
};

// Pure state transition model. Coordinates and bounds use physical desktop
// pixels, with right/bottom excluded. No input is sent to the operating system.
class InputModel {
public:
    InputModel(std::vector<ModelDevice> devices, Bounds desktop, Bounds primary);
    ModelResult apply(const InputSample& sample);
    void commit(std::size_t device, const Dispatch& dispatch, std::size_t inserted);
    Dispatch disconnect(std::size_t device);
    void reconnect(std::size_t device);
    void set_bounds(std::size_t device, Bounds bounds);
    void set_allowed(std::size_t device, std::vector<Bounds> allowed);
    void set_desktop(Bounds desktop, Bounds primary);
    Point position(std::size_t device) const;
    void seed_positions(Point native_position, Bounds native_monitor);
    bool can_move_native(std::size_t device) const noexcept;
    Dispatch release_all() const;
    std::size_t size() const noexcept;

private:
    struct State {
        ModelDevice config;
        Point position;
        std::int64_t residue_x = 0;
        std::int64_t residue_y = 0;
        std::uint64_t last_sequence = 0;
        bool connected = true;
    };

    std::vector<State> states_;
    Bounds desktop_;
    Bounds primary_;
    Router router_;
};

}  // namespace ms
