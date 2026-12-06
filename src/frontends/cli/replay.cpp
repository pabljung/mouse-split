#include "replay.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

namespace ms {
namespace {

Bounds read_bounds(std::istream& input) {
    Bounds bounds{};
    if (!(input >> bounds.left >> bounds.top >> bounds.right >> bounds.bottom)) {
        throw std::invalid_argument("Invalid trace bounds");
    }
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        throw std::invalid_argument("Trace bounds have no positive area");
    }
    return bounds;
}

void ensure_end(std::istream& input) {
    std::string extra;
    if (input >> extra) {
        throw std::invalid_argument("Unexpected data after trace record");
    }
}

}  // namespace

std::vector<TraceRecord> parse_trace(std::istream& input, std::size_t maximum_records) {
    std::vector<TraceRecord> records;
    std::string line;
    std::uint64_t previous_time = 0;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        if (line.size() > 1024) {
            throw std::invalid_argument("Trace line is longer than 1024 bytes");
        }
        const auto meaningful = line.find_first_not_of(" \t\r\n");
        if (meaningful == std::string::npos || line[meaningful] == '#') {
            continue;
        }
        if (records.size() >= maximum_records) {
            throw std::length_error("Trace record limit exceeded");
        }
        std::istringstream fields(line);
        TraceRecord record;
        std::string command;
        if (!(fields >> record.time_us >> command)) {
            throw std::invalid_argument("Trace record must start with time_us and command");
        }
        if (!records.empty() && record.time_us < previous_time) {
            throw std::invalid_argument("Trace timestamps must be nondecreasing");
        }
        previous_time = record.time_us;
        if (command == "sample") {
            int absolute = 0;
            int virtual_desktop = 0;
            if (!(fields >> record.sample.device >> record.sample.sequence >>
                  absolute >> virtual_desktop >> record.sample.motion.x >> record.sample.motion.y >>
                  record.sample.down >> record.sample.up >> record.sample.wheel >>
                  record.sample.horizontal_wheel)) {
                throw std::invalid_argument("Invalid sample record on line " +
                                            std::to_string(line_number));
            }
            if ((absolute != 0 && absolute != 1) ||
                (virtual_desktop != 0 && virtual_desktop != 1)) {
                throw std::invalid_argument("Absolute and virtual flags must be 0 or 1");
            }
            constexpr unsigned valid_buttons = (1u << button_count) - 1;
            if (((record.sample.down | record.sample.up) & ~valid_buttons) != 0) {
                throw std::invalid_argument("Trace button mask uses an unsupported bit");
            }
            record.sample.absolute = absolute != 0;
            record.sample.virtual_desktop = virtual_desktop != 0;
            record.sample.time_us = record.time_us;
        } else if (command == "disconnect") {
            record.kind = TraceKind::disconnect;
            if (!(fields >> record.device)) throw std::invalid_argument("Invalid disconnect");
        } else if (command == "reconnect") {
            record.kind = TraceKind::reconnect;
            if (!(fields >> record.device)) throw std::invalid_argument("Invalid reconnect");
        } else if (command == "bounds") {
            record.kind = TraceKind::bounds;
            if (!(fields >> record.device)) throw std::invalid_argument("Invalid device bounds");
            record.bounds = read_bounds(fields);
        } else if (command == "desktop") {
            record.kind = TraceKind::desktop;
            record.bounds = read_bounds(fields);
            record.primary = read_bounds(fields);
        } else if (command == "hook_lost") {
            record.kind = TraceKind::hook_lost;
        } else if (command == "dispatch_fail") {
            record.kind = TraceKind::dispatch_fail;
        } else if (command == "dispatch_partial") {
            record.kind = TraceKind::dispatch_partial;
            if (!(fields >> record.inserted)) throw std::invalid_argument("Invalid partial count");
        } else {
            throw std::invalid_argument("Unknown trace command on line " +
                                        std::to_string(line_number));
        }
        ensure_end(fields);
        records.push_back(record);
    }
    if (input.bad()) {
        throw std::runtime_error("Trace read failed");
    }
    return records;
}

void write_trace(std::ostream& output, const std::vector<TraceRecord>& records) {
    output << "# time_us command ...\n";
    for (const auto& record : records) {
        output << record.time_us << ' ';
        switch (record.kind) {
        case TraceKind::sample: {
            const auto& sample = record.sample;
            output << "sample " << sample.device << ' ' << sample.sequence << ' '
                   << (sample.absolute ? 1 : 0) << ' ' << (sample.virtual_desktop ? 1 : 0) << ' '
                   << sample.motion.x << ' ' << sample.motion.y << ' '
                   << sample.down << ' ' << sample.up << ' '
                   << sample.wheel << ' ' << sample.horizontal_wheel;
            break;
        }
        case TraceKind::disconnect:
            output << "disconnect " << record.device;
            break;
        case TraceKind::reconnect:
            output << "reconnect " << record.device;
            break;
        case TraceKind::bounds:
            output << "bounds " << record.device << ' ' << record.bounds.left << ' '
                   << record.bounds.top << ' ' << record.bounds.right << ' ' << record.bounds.bottom;
            break;
        case TraceKind::desktop:
            output << "desktop " << record.bounds.left << ' ' << record.bounds.top << ' '
                   << record.bounds.right << ' ' << record.bounds.bottom << ' '
                   << record.primary.left << ' ' << record.primary.top << ' '
                   << record.primary.right << ' ' << record.primary.bottom;
            break;
        case TraceKind::hook_lost:
            output << "hook_lost";
            break;
        case TraceKind::dispatch_fail:
            output << "dispatch_fail";
            break;
        case TraceKind::dispatch_partial:
            output << "dispatch_partial " << record.inserted;
            break;
        }
        output << '\n';
    }
}

ReplayEngine::ReplayEngine(std::vector<ModelDevice> devices, Bounds desktop, Bounds primary)
    : model_(std::move(devices), desktop, primary) {}

void ReplayEngine::mix(std::uint64_t value) noexcept {
    stats_.digest ^= value;
    stats_.digest *= 1099511628211ull;
}

void ReplayEngine::account_release(std::size_t device) {
    const auto releases = model_.release_all();
    stats_.release_attempts += releases.count;
    // A simulated successful release changes only the model. Real SendInput
    // release failure is a separate integration and physical test condition.
    model_.commit(device, releases, releases.count);
}

void ReplayEngine::run(const std::vector<TraceRecord>& trace) {
    for (const auto& record : trace) {
        apply(record);
    }
}

void ReplayEngine::apply(const TraceRecord& record) {
    mix(record.time_us);
    mix(static_cast<unsigned>(record.kind));
    switch (record.kind) {
    case TraceKind::sample: {
        mix(record.sample.device);
        mix(record.sample.sequence);
        mix(record.sample.absolute ? 1 : 0);
        mix(record.sample.virtual_desktop ? 1 : 0);
        mix(static_cast<std::uint32_t>(record.sample.motion.x));
        mix(static_cast<std::uint32_t>(record.sample.motion.y));
        mix(record.sample.down);
        mix(record.sample.up);
        mix(static_cast<std::uint32_t>(record.sample.wheel));
        mix(static_cast<std::uint32_t>(record.sample.horizontal_wheel));
        const auto result = model_.apply(record.sample);
        mix(static_cast<unsigned>(result.status));
        mix(static_cast<std::uint32_t>(result.position.x));
        mix(static_cast<std::uint32_t>(result.position.y));
        mix(result.dispatch.count);
        mix(result.dispatch.contention ? 1 : 0);
        for (std::size_t index = 0; index < result.dispatch.count; ++index) {
            const auto& action = result.dispatch.actions[index];
            mix(static_cast<unsigned>(action.kind));
            mix(static_cast<unsigned>(action.button));
            mix(static_cast<std::uint32_t>(action.delta));
        }
        if (result.status == SampleStatus::duplicate) {
            ++stats_.duplicate;
            return;
        }
        if (result.status == SampleStatus::out_of_order) {
            ++stats_.out_of_order;
            return;
        }
        if (result.status == SampleStatus::disconnected) {
            ++stats_.disconnected;
            return;
        }
        ++stats_.accepted;
        stats_.contention += result.dispatch.contention ? 1 : 0;
        if (!stats_.hook_available || dispatch_fail_) {
            return;
        }
        const auto inserted = (std::min)(result.dispatch.count, next_inserted_);
        model_.commit(record.sample.device, result.dispatch, inserted);
        stats_.submitted += inserted;
        mix(inserted);
        next_inserted_ = (std::numeric_limits<std::size_t>::max)();
        break;
    }
    case TraceKind::disconnect:
        mix(record.device);
        model_.disconnect(record.device);
        account_release(record.device);
        break;
    case TraceKind::reconnect:
        mix(record.device);
        model_.reconnect(record.device);
        break;
    case TraceKind::bounds:
        mix(record.device);
        mix(static_cast<std::uint32_t>(record.bounds.left));
        mix(static_cast<std::uint32_t>(record.bounds.top));
        mix(static_cast<std::uint32_t>(record.bounds.right));
        mix(static_cast<std::uint32_t>(record.bounds.bottom));
        model_.set_bounds(record.device, record.bounds);
        account_release(record.device);
        break;
    case TraceKind::desktop:
        mix(static_cast<std::uint32_t>(record.bounds.left));
        mix(static_cast<std::uint32_t>(record.bounds.top));
        mix(static_cast<std::uint32_t>(record.bounds.right));
        mix(static_cast<std::uint32_t>(record.bounds.bottom));
        mix(static_cast<std::uint32_t>(record.primary.left));
        mix(static_cast<std::uint32_t>(record.primary.top));
        mix(static_cast<std::uint32_t>(record.primary.right));
        mix(static_cast<std::uint32_t>(record.primary.bottom));
        model_.set_desktop(record.bounds, record.primary);
        account_release(0);
        break;
    case TraceKind::hook_lost:
        stats_.hook_available = false;
        ++stats_.fault_events;
        account_release(0);
        break;
    case TraceKind::dispatch_fail:
        dispatch_fail_ = true;
        ++stats_.fault_events;
        account_release(0);
        break;
    case TraceKind::dispatch_partial:
        mix(record.inserted);
        next_inserted_ = record.inserted;
        ++stats_.fault_events;
        break;
    }
}

const ReplayStats& ReplayEngine::stats() const noexcept {
    return stats_;
}

const InputModel& ReplayEngine::model() const noexcept {
    return model_;
}

}  // namespace ms
