#include "engine.hpp"

#include <algorithm>

namespace ms {
namespace {

int clamp_axis(std::int64_t value, int low, int high) {
    return static_cast<int>(std::clamp(value, std::int64_t{low}, std::int64_t{high} - 1));
}

int from_axis(int value, int low, int high) {
    const auto span = std::int64_t{high} - low;
    return static_cast<int>(low + (span - 1) * std::clamp(value, 0, 65535) / 65535);
}

int to_axis(int value, int low, int high) {
    const auto span = std::int64_t{high} - low;
    const auto offset = std::int64_t{clamp_axis(value, low, high)} - low;
    // Target the center of the pixel's interval in the Win32 16-bit range.
    return static_cast<int>((offset * 65536 + 32768) / span);
}

}  // namespace

bool contains(Bounds bounds, Point point) {
    return point.x >= bounds.left && point.x < bounds.right &&
           point.y >= bounds.top && point.y < bounds.bottom;
}

Point center(Bounds bounds) {
    return {
        static_cast<int>((std::int64_t{bounds.right} - bounds.left) / 2 + bounds.left),
        static_cast<int>((std::int64_t{bounds.bottom} - bounds.top) / 2 + bounds.top),
    };
}

Point move_relative(Point point, Point delta, Bounds target) {
    return {
        clamp_axis(std::int64_t{point.x} + delta.x, target.left, target.right),
        clamp_axis(std::int64_t{point.y} + delta.y, target.top, target.bottom),
    };
}

Point from_absolute(Point normalized, Bounds desktop) {
    return {
        from_axis(normalized.x, desktop.left, desktop.right),
        from_axis(normalized.y, desktop.top, desktop.bottom),
    };
}

Point to_absolute(Point point, Bounds desktop) {
    return {
        to_axis(point.x, desktop.left, desktop.right),
        to_axis(point.y, desktop.top, desktop.bottom),
    };
}

Dispatch Router::plan(std::size_t device, MouseFrame frame) const {
    Dispatch result;
    if (owner_ && *owner_ != device) {
        result.contention = (frame.down | frame.up) != 0 ||
                            frame.wheel != 0 || frame.horizontal_wheel != 0;
        return result;
    }

    const unsigned down = frame.down & ~held_;
    const unsigned up = frame.up & (held_ | down);
    const bool interaction = (down | up) != 0 ||
                             frame.wheel != 0 || frame.horizontal_wheel != 0;
    if (!interaction && !(frame.moved && owner_)) {
        return result;
    }

    result.append({ActionKind::move});
    for (unsigned index = 0; index < button_count; ++index) {
        const auto button = static_cast<Button>(index);
        if (down & button_bit(button)) {
            result.append({ActionKind::down, button});
        }
        if (up & button_bit(button)) {
            result.append({ActionKind::up, button});
        }
    }
    if (frame.wheel != 0) {
        result.append({ActionKind::wheel, Button::left, frame.wheel});
    }
    if (frame.horizontal_wheel != 0) {
        result.append({ActionKind::horizontal_wheel, Button::left, frame.horizontal_wheel});
    }
    return result;
}

void Router::commit(std::size_t device, Action action) {
    if (action.kind == ActionKind::down) {
        held_ |= button_bit(action.button);
        owner_ = device;
    } else if (action.kind == ActionKind::up) {
        held_ &= ~button_bit(action.button);
        if (held_ == 0) {
            owner_.reset();
        }
    }
}

Dispatch Router::releases() const {
    Dispatch result;
    for (unsigned index = 0; index < button_count; ++index) {
        const auto button = static_cast<Button>(index);
        if (held_ & button_bit(button)) {
            result.append({ActionKind::up, button});
        }
    }
    return result;
}

InputFlowStatus InputFlowWatch::sample(std::uint64_t now_ms, std::uint64_t raw,
                                       std::uint64_t blocked) {
    constexpr std::uint64_t grace_ms = 200;
    const bool has_raw = raw != previous_raw_;
    const bool has_block = blocked != previous_blocked_;
    if (has_raw) {
        legacy_only_since_.reset();
    } else if (has_block && !legacy_only_since_) {
        legacy_only_since_ = now_ms;
    }
    if (has_block) {
        raw_only_since_.reset();
        raw_baseline_ = raw;
    } else if (has_raw && !raw_only_since_) {
        raw_only_since_ = now_ms;
    }
    previous_raw_ = raw;
    previous_blocked_ = blocked;

    if (legacy_only_since_ && now_ms - *legacy_only_since_ >= grace_ms) {
        return InputFlowStatus::legacy_only;
    }
    if (raw_only_since_ && now_ms - *raw_only_since_ >= grace_ms &&
        raw - raw_baseline_ >= 3) {
        return InputFlowStatus::raw_only;
    }
    return InputFlowStatus::healthy;
}

}  // namespace ms
