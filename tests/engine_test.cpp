#include "../src/engine.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

using namespace ms;

void expect(bool condition, const char* description) {
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        std::exit(1);
    }
}

void geometry() {
    constexpr Bounds screen_a{-1920, -1200, 0, 0};
    constexpr Bounds screen_b{0, 0, 2560, 1440};
    const auto a = center(screen_a);
    const auto b = center(screen_b);
    expect(a.x == -960 && a.y == -600, "negative-coordinate center");
    expect(b.x == 1280 && b.y == 720, "other monitor has its own center");
    const auto moved_a = move_relative(a, {8000, -8000}, screen_a);
    expect(moved_a.x == -1 && moved_a.y == -1200, "clamp both edges independently");
    expect(contains(screen_a, moved_a) && !contains(screen_a, {0, 0}), "half-open bounds");
    const auto moved_b = move_relative(
        b, {std::numeric_limits<int>::max(), std::numeric_limits<int>::min()}, screen_b);
    expect(moved_b.x == 2559 && moved_b.y == 0, "relative delta stays in range without overflow");

    constexpr Bounds desktop{-1920, -1200, 2560, 1440};
    const auto first = from_absolute({0, 0}, desktop);
    const auto last = from_absolute({65535, 65535}, desktop);
    expect(first.x == -1920 && first.y == -1200, "Raw Input normalized minimum");
    expect(last.x == 2559 && last.y == 1439, "Raw Input normalized maximum");
    for (int x = desktop.left; x < desktop.right; ++x) {
        const auto normalized = to_absolute({x, -1}, desktop);
        expect(normalized.x * (desktop.right - desktop.left) / 65536 + desktop.left == x,
               "SendInput normalization selects the intended pixel");
    }
    const auto wide = to_absolute({65535, 0}, {0, 0, 65536, 1});
    expect(wide.x == 65535 && wide.y == 32768, "SendInput precision limit");
}

void arbitration() {
    Router router;
    const auto left = button_bit(Button::left);
    const auto x2 = button_bit(Button::x2);
    expect(router.plan(0, {true}).count == 0, "idle movement stays virtual");
    expect(router.plan(0, {false, 0, left}).count == 0, "unmatched button up ignored");

    const auto start = router.plan(0, {true, left});
    expect(start.count == 2 && start.actions[0].kind == ActionKind::move &&
               start.actions[1].kind == ActionKind::down,
           "move before down");
    router.commit(0, start.actions[0]);
    expect(router.releases().count == 0, "partial submission without down does not hold a button");
    router.commit(0, start.actions[1]);
    expect(router.plan(0, {true}).count == 1, "owner drag moves native cursor");
    const auto contender = router.plan(1, {true, left, 0, 120});
    expect(contender.count == 0 && contender.contention,
           "other device click and wheel suppressed during owner drag");
    expect(router.plan(1, {true}).count == 0 && !router.plan(1, {true}).contention,
           "other device movement stays virtual");
    expect(router.plan(0, {false, left}).count == 0, "repeated owner down ignored");

    const auto second = router.plan(0, {false, x2});
    router.commit(0, second.actions[1]);
    const auto release = router.plan(0, {false, 0, left});
    router.commit(0, release.actions[1]);
    expect(router.plan(1, {false, left}).contention, "second owner button retains arbitration");
    const auto cleanup = router.releases();
    expect(cleanup.count == 1 && cleanup.actions[0].kind == ActionKind::up &&
               cleanup.actions[0].button == Button::x2,
           "cleanup releases precisely the remaining synthetic button");
    router.commit(0, cleanup.actions[0]);
    expect(router.plan(1, {false, 0, left}).count == 0, "dropped click is never replayed");

    const auto click_and_scroll = router.plan(1, {false, x2, x2, -120, 60});
    expect(click_and_scroll.count == 5 &&
               click_and_scroll.actions[1].kind == ActionKind::down &&
               click_and_scroll.actions[2].kind == ActionKind::up &&
               click_and_scroll.actions[3].kind == ActionKind::wheel &&
               click_and_scroll.actions[3].delta == -120 &&
               click_and_scroll.actions[4].kind == ActionKind::horizontal_wheel &&
               click_and_scroll.actions[4].delta == 60,
           "following device may click and scroll after owner release");
    const unsigned all_buttons = (1u << button_count) - 1;
    const auto full_packet = router.plan(0, {true, all_buttons, all_buttons, -120, 120});
    expect(full_packet.count == full_packet.actions.size(), "complete packet fits dispatch buffer");
}

}  // namespace

int main() {
    geometry();
    arbitration();
    ms::InputFlowWatch neither;
    expect(neither.sample(500, 0, 0) == ms::InputFlowStatus::healthy, "idle hook state provides no evidence");
    ms::InputFlowWatch raw_only;
    expect(raw_only.sample(0, 3, 0) == ms::InputFlowStatus::healthy, "allow delayed hook activity");
    expect(raw_only.sample(200, 3, 0) == ms::InputFlowStatus::raw_only, "detect raw without hook activity");
    ms::InputFlowWatch legacy_only;
    expect(legacy_only.sample(0, 0, 1) == ms::InputFlowStatus::healthy, "allow delayed raw activity");
    expect(legacy_only.sample(200, 0, 1) == ms::InputFlowStatus::legacy_only, "detect hook without raw activity");
    ms::InputFlowWatch skew;
    expect(skew.sample(0, 3, 0) == ms::InputFlowStatus::healthy &&
           skew.sample(199, 3, 1) == ms::InputFlowStatus::healthy,
           "counter skew is not evidence of packet loss");
    std::cout << "Engine tests passed.\n";
}
