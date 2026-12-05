#pragma once

#include <cstdint>

namespace ms {

// QPC ticks per requested visual submission. A mode reporting no usable rate
// uses 60 Hz; the input queue is processed independently of this calculation.
constexpr std::int64_t presentation_period(std::int64_t frequency, unsigned refresh_hz) {
    const auto hz = refresh_hz > 1 ? static_cast<std::int64_t>(refresh_hz) : 60;
    return frequency / hz + (frequency % hz != 0);
}

constexpr std::int64_t presentation_due(std::int64_t now, std::int64_t last, std::int64_t period) {
    return last && last + period > now ? last + period : now;
}

} // namespace ms
