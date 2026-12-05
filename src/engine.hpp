#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ms {

struct Point {
    int x;
    int y;
};

struct Bounds {
    int left;
    int top;
    int right;
    int bottom;
};

bool contains(Bounds bounds, Point point);
Point center(Bounds bounds);
Point move_relative(Point point, Point delta, Bounds target);
bool contains_any(const std::vector<Bounds>& allowed, Point point);
Point clamp_allowed(Point point, const std::vector<Bounds>& allowed);
Point move_relative_allowed(Point point, Point delta, const std::vector<Bounds>& allowed);
Point from_absolute(Point normalized, Bounds desktop);
Point to_absolute(Point point, Bounds desktop);
Point project_position(Point point, Bounds source, Bounds target);

enum class Button : unsigned { left, right, middle, x1, x2, count };
constexpr unsigned button_count = static_cast<unsigned>(Button::count);

enum class ActionKind { move, down, up, wheel, horizontal_wheel };

struct Action {
    ActionKind kind;
    Button button = Button::left;
    int delta = 0;
};

struct MouseFrame {
    bool moved = false;
    unsigned down = 0;
    unsigned up = 0;
    int wheel = 0;
    int horizontal_wheel = 0;
};

struct Dispatch {
    std::array<Action, 1 + 2 * button_count + 2> actions{};
    std::size_t count = 0;
    bool contention = false;

    void append(Action action) {
        actions.at(count) = action;
        ++count;
    }
};

constexpr unsigned button_bit(Button button) {
    return 1u << static_cast<unsigned>(button);
}

class Router {
public:
    bool accepts(std::size_t device) const noexcept;
    Dispatch plan(std::size_t device, MouseFrame frame) const;
    void commit(std::size_t device, Action action);
    Dispatch releases() const;

private:
    std::optional<std::size_t> owner_;
    unsigned held_ = 0;
};

enum class InputFlowStatus { healthy, legacy_only, raw_only };

// Aggregate health signal for the experimental hook. No packet attribution or
// one-to-one correspondence is assumed.
class InputFlowWatch {
public:
    InputFlowStatus sample(std::uint64_t now_ms, std::uint64_t raw, std::uint64_t blocked);

private:
    std::uint64_t previous_raw_ = 0;
    std::uint64_t previous_blocked_ = 0;
    std::uint64_t raw_baseline_ = 0;
    std::optional<std::uint64_t> legacy_only_since_;
    std::optional<std::uint64_t> raw_only_since_;
};

}  // namespace ms
