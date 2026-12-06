#include "input_model.hpp"

#include <algorithm>
#include <climits>
#include <stdexcept>
#include <utility>

namespace ms {
namespace {

void validate(Bounds bounds) {
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        throw std::invalid_argument("Monitor and desktop bounds must have positive area");
    }
}

unsigned swap_primary_buttons(unsigned mask) {
    const unsigned left = button_bit(Button::left);
    const unsigned right = button_bit(Button::right);
    return (mask & ~(left | right)) |
           ((mask & left) ? right : 0u) |
           ((mask & right) ? left : 0u);
}

int scaled_delta(int motion, int sensitivity_milli, std::int64_t& residue) {
    const auto scaled = std::int64_t{motion} * sensitivity_milli + residue;
    residue = scaled % 1000;
    const auto whole = scaled / 1000;
    if (whole > INT_MAX || whole < INT_MIN) {
        throw std::overflow_error("Scaled movement exceeds int range");
    }
    return static_cast<int>(whole);
}

}  // namespace

InputModel::InputModel(std::vector<ModelDevice> devices, Bounds desktop, Bounds primary)
    : desktop_(desktop), primary_(primary) {
    validate(desktop);
    validate(primary);
    states_.reserve(devices.size());
    for (auto& device : devices) {
        validate(device.bounds);
        for (const auto& region : device.allowed) validate(region);
        if (device.sensitivity_milli < 1 || device.sensitivity_milli > 10000) {
            throw std::invalid_argument("Sensitivity must be 1..10000 milli");
        }
        const Point start = device.allowed.empty()
            ? center(device.bounds) : clamp_allowed(center(device.bounds), device.allowed);
        states_.push_back({std::move(device), start});
    }
}

ModelResult InputModel::apply(const InputSample& sample) {
    auto& state = states_.at(sample.device);
    ModelResult result;
    result.position = state.position;
    if (!state.connected) {
        result.status = SampleStatus::disconnected;
        return result;
    }
    if (sample.sequence != 0 && sample.sequence <= state.last_sequence) {
        result.status = sample.sequence == state.last_sequence
            ? SampleStatus::duplicate : SampleStatus::out_of_order;
        return result;
    }
    const Point before = state.position;
    Point next = state.position;
    auto residue_x = state.residue_x;
    auto residue_y = state.residue_y;
    if (sample.absolute) {
        const auto& source = sample.virtual_desktop ? desktop_ : primary_;
        const auto absolute = from_absolute(sample.motion, source);
        next = state.config.allowed.empty()
            ? move_relative(absolute, {0, 0}, state.config.bounds)
            : clamp_allowed(absolute, state.config.allowed);
        residue_x = 0;
        residue_y = 0;
    } else {
        const Point delta{
            scaled_delta(sample.motion.x, state.config.sensitivity_milli, residue_x),
            scaled_delta(sample.motion.y, state.config.sensitivity_milli, residue_y),
        };
        next = state.config.allowed.empty()
            ? move_relative(state.position, delta, state.config.bounds)
            : move_relative_allowed(state.position, delta, state.config.allowed);
    }
    if (sample.sequence != 0) {
        state.last_sequence = sample.sequence;
    }
    state.position = next;
    state.residue_x = residue_x;
    state.residue_y = residue_y;

    result.position = state.position;
    result.frame.moved = before.x != state.position.x || before.y != state.position.y;
    result.frame.down = state.config.swap_buttons
        ? swap_primary_buttons(sample.down) : sample.down;
    result.frame.up = state.config.swap_buttons
        ? swap_primary_buttons(sample.up) : sample.up;
    result.frame.wheel = sample.wheel;
    result.frame.horizontal_wheel = sample.horizontal_wheel;
    result.dispatch = router_.plan(sample.device, result.frame);
    return result;
}

void InputModel::commit(std::size_t device, const Dispatch& dispatch, std::size_t inserted) {
    if (inserted > dispatch.count) {
        throw std::invalid_argument("Inserted actions exceed planned actions");
    }
    for (std::size_t index = 0; index < inserted; ++index) {
        router_.commit(device, dispatch.actions[index]);
    }
}

Dispatch InputModel::disconnect(std::size_t device) {
    auto& state = states_.at(device);
    state.connected = false;
    state.residue_x = 0;
    state.residue_y = 0;
    // Router only tracks the native stream's synthetic button state. Release
    // every held button when any source is removed; this is conservative.
    return router_.releases();
}

void InputModel::reconnect(std::size_t device) {
    auto& state = states_.at(device);
    state.connected = true;
    state.last_sequence = 0;
    state.residue_x = 0;
    state.residue_y = 0;
}

void InputModel::set_bounds(std::size_t device, Bounds bounds) {
    validate(bounds);
    auto& state = states_.at(device);
    state.config.bounds = bounds;
    state.position = state.config.allowed.empty()
        ? move_relative(state.position, {0, 0}, bounds)
        : clamp_allowed(state.position, state.config.allowed);
}

void InputModel::set_allowed(std::size_t device, std::vector<Bounds> allowed) {
    for (const auto& region : allowed) validate(region);
    auto& state = states_.at(device);
    state.config.allowed = std::move(allowed);
    state.position = state.config.allowed.empty()
        ? move_relative(state.position, {0, 0}, state.config.bounds)
        : clamp_allowed(state.position, state.config.allowed);
}

void InputModel::set_desktop(Bounds desktop, Bounds primary) {
    validate(desktop);
    validate(primary);
    desktop_ = desktop;
    primary_ = primary;
}

Point InputModel::position(std::size_t device) const {
    return states_.at(device).position;
}

void InputModel::seed_positions(Point native_position, Bounds native_monitor) {
    validate(native_monitor);
    for (auto& state : states_) {
        const auto projected = !state.config.allowed.empty() &&
                               contains_any(state.config.allowed, native_position)
            ? native_position
            : project_position(native_position, native_monitor, state.config.bounds);
        state.position = state.config.allowed.empty()
            ? projected : clamp_allowed(projected, state.config.allowed);
        state.residue_x = 0;
        state.residue_y = 0;
    }
}

bool InputModel::can_move_native(std::size_t device) const noexcept {
    return router_.accepts(device);
}

Dispatch InputModel::release_all() const {
    return router_.releases();
}

std::size_t InputModel::size() const noexcept {
    return states_.size();
}

}  // namespace ms
