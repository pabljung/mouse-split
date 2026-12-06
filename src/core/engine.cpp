#include "engine.hpp"

#include <algorithm>
#include <cmath>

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

int project_axis(int value, int from_low, int from_high, int to_low, int to_high) {
    const auto source_span = static_cast<std::uint64_t>(std::int64_t{from_high} - from_low - 1);
    if (!source_span) return to_low;
    const auto target_span = static_cast<std::uint64_t>(std::int64_t{to_high} - to_low - 1);
    const auto offset = static_cast<std::uint64_t>(
        std::int64_t{clamp_axis(value, from_low, from_high)} - from_low);
    const auto projected = (offset * target_span + source_span / 2) / source_span;
    return static_cast<int>(std::int64_t{to_low} + static_cast<std::int64_t>(projected));
}

struct RayInterval {
    double first;
    double last;
    Bounds rect;
};

bool clip_axis(double origin, double delta, double low, double high,
               double& first, double& last) {
    if (delta == 0) return origin >= low && origin <= high;
    double a = (low - origin) / delta;
    double b = (high - origin) / delta;
    if (a > b) std::swap(a, b);
    first = std::max(first, a);
    last = std::min(last, b);
    return first <= last;
}

// Follow only the connected portion of the requested straight-line motion.
// Intersections are with monitor edges, so cost depends on monitor count, not
// mouse delta or polling rate. Touching edges form a continuous corridor.
Point sweep(Point point, Point delta, const std::vector<Bounds>& allowed) {
    const double end_x = double(point.x) + delta.x;
    const double end_y = double(point.y) + delta.y;
    std::vector<RayInterval> hits;
    hits.reserve(allowed.size());
    for (const auto& rect : allowed) {
        double first = 0;
        double last = 1;
        if (clip_axis(point.x, delta.x, rect.left, rect.right, first, last) &&
            clip_axis(point.y, delta.y, rect.top, rect.bottom, first, last)) {
            hits.push_back({first, last, rect});
        }
    }
    std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    constexpr double epsilon = 1e-9;
    double reachable = 0;
    Bounds boundary = allowed.front();
    for (const auto& hit : hits) {
        if (hit.first > reachable + epsilon) break;
        if (hit.last > reachable) {
            reachable = hit.last;
            boundary = hit.rect;
        }
    }
    if (reachable >= 1 - epsilon) {
        const Point target{static_cast<int>(end_x), static_cast<int>(end_y)};
        if (contains_any(allowed, target)) return target;
        return clamp_allowed(target, allowed);
    }

    const double edge_x = point.x + delta.x * reachable;
    const double edge_y = point.y + delta.y * reachable;
    const Point stopped = move_relative(
        {static_cast<int>(std::llround(edge_x)), static_cast<int>(std::llround(edge_y))},
        {0, 0}, boundary);
    const bool wall_x = (delta.x > 0 && std::abs(edge_x - boundary.right) < epsilon) ||
                        (delta.x < 0 && std::abs(edge_x - boundary.left) < epsilon);
    const bool wall_y = (delta.y > 0 && std::abs(edge_y - boundary.bottom) < epsilon) ||
                        (delta.y < 0 && std::abs(edge_y - boundary.top) < epsilon);
    if (wall_x && wall_y) return stopped;

    // Slide on the struck edge. Once the tangent reaches an adjoining monitor,
    // the remaining normal movement may continue there. Each axis pass walks
    // merged intervals rather than individual pixels.
    const auto axis = [&](Point current, bool horizontal, std::int64_t target) {
        std::vector<std::pair<std::int64_t, std::int64_t>> spans;
        for (const auto& rect : allowed) {
            if (horizontal ? (current.y >= rect.top && current.y < rect.bottom)
                           : (current.x >= rect.left && current.x < rect.right)) {
                spans.emplace_back(horizontal ? rect.left : rect.top,
                                   horizontal ? rect.right : rect.bottom);
            }
        }
        std::sort(spans.begin(), spans.end());
        const std::int64_t value = horizontal ? current.x : current.y;
        std::int64_t low = value;
        std::int64_t high = value + 1;
        for (const auto& span : spans) {
            if (span.first <= value && value < span.second) {
                low = span.first;
                high = span.second;
                break;
            }
        }
        bool changed;
        do {
            changed = false;
            for (const auto& span : spans) {
                if (span.first <= high && span.second >= low &&
                    (span.first < low || span.second > high)) {
                    low = std::min(low, span.first);
                    high = std::max(high, span.second);
                    changed = true;
                }
            }
        } while (changed);
        const int result = static_cast<int>(std::clamp(target, low, high - 1));
        if (horizontal) current.x = result;
        else current.y = result;
        return current;
    };
    if (wall_x) {
        auto slid = axis(stopped, false, std::int64_t{point.y} + delta.y);
        return axis(slid, true, std::int64_t{point.x} + delta.x);
    }
    if (wall_y) {
        auto slid = axis(stopped, true, std::int64_t{point.x} + delta.x);
        return axis(slid, false, std::int64_t{point.y} + delta.y);
    }
    return stopped;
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

bool contains_any(const std::vector<Bounds>& allowed, Point point) {
    return std::any_of(allowed.begin(), allowed.end(), [&](Bounds rect) {
        return contains(rect, point);
    });
}

Point clamp_allowed(Point point, const std::vector<Bounds>& allowed) {
    if (allowed.empty()) return point;
    Point closest = move_relative(point, {0, 0}, allowed.front());
    auto distance = [&](Point candidate) {
        const auto dx = static_cast<long double>(std::int64_t{point.x} - candidate.x);
        const auto dy = static_cast<long double>(std::int64_t{point.y} - candidate.y);
        return dx * dx + dy * dy;
    };
    auto best = distance(closest);
    for (std::size_t index = 1; index < allowed.size(); ++index) {
        const auto candidate = move_relative(point, {0, 0}, allowed[index]);
        const auto value = distance(candidate);
        if (value < best || (value == best &&
            (candidate.x < closest.x ||
             (candidate.x == closest.x && candidate.y < closest.y)))) {
            closest = candidate;
            best = value;
        }
    }
    return closest;
}

Point move_relative_allowed(Point point, Point delta, const std::vector<Bounds>& allowed) {
    if (allowed.empty()) return point;
    if (allowed.size() == 1) return move_relative(point, delta, allowed.front());
    if (!contains_any(allowed, point)) point = clamp_allowed(point, allowed);
    if (delta.x == 0 && delta.y == 0) return point;
    return sweep(point, delta, allowed);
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

Point project_position(Point point, Bounds source, Bounds target) {
    return {
        project_axis(point.x, source.left, source.right, target.left, target.right),
        project_axis(point.y, source.top, source.bottom, target.top, target.bottom),
    };
}

bool Router::accepts(std::size_t device) const noexcept {
    return !owner_ || *owner_ == device;
}

Dispatch Router::plan(std::size_t device, MouseFrame frame) const {
    Dispatch result;
    if (!accepts(device)) {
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
