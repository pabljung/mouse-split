#pragma once

#include "core/input_model.hpp"

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace ms {

enum class TraceKind {
    sample,
    disconnect,
    reconnect,
    bounds,
    desktop,
    hook_lost,
    dispatch_fail,
    dispatch_partial,
};

struct TraceRecord {
    TraceKind kind = TraceKind::sample;
    std::uint64_t time_us = 0;
    InputSample sample{};
    std::size_t device = 0;
    Bounds bounds{};
    Bounds primary{};
    std::size_t inserted = 0;
};

std::vector<TraceRecord> parse_trace(std::istream& input, std::size_t maximum_records = 1000000);
void write_trace(std::ostream& output, const std::vector<TraceRecord>& records);

struct ReplayStats {
    std::uint64_t accepted = 0;
    std::uint64_t duplicate = 0;
    std::uint64_t out_of_order = 0;
    std::uint64_t disconnected = 0;
    std::uint64_t submitted = 0;
    std::uint64_t contention = 0;
    std::uint64_t fault_events = 0;
    std::uint64_t release_attempts = 0;
    std::uint64_t digest = 14695981039346656037ull;
    bool hook_available = true;
};

// Deterministic simulation. A failed hook stops native dispatch in this model.
// It makes no claim about when Windows would detect or remove a real hook.
class ReplayEngine {
public:
    ReplayEngine(std::vector<ModelDevice> devices, Bounds desktop, Bounds primary);
    void run(const std::vector<TraceRecord>& trace);
    void apply(const TraceRecord& record);
    const ReplayStats& stats() const noexcept;
    const InputModel& model() const noexcept;

private:
    void account_release(std::size_t device);
    void mix(std::uint64_t value) noexcept;

    InputModel model_;
    ReplayStats stats_;
    std::size_t next_inserted_ = static_cast<std::size_t>(-1);
    bool dispatch_fail_ = false;
};

}  // namespace ms
