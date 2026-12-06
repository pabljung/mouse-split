#include "frontends/cli/replay.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace ms;

void check(bool value, const char* name) {
    if (!value) {
        std::cerr << "FAIL " << name << '\n';
        std::exit(1);
    }
}

InputSample sample(std::size_t device, std::uint64_t sequence,
                   int x = 0, int y = 0, unsigned down = 0, unsigned up = 0,
                   int wheel = 0) {
    InputSample input{};
    input.device = device;
    input.sequence = sequence;
    input.motion = {x, y};
    input.down = down;
    input.up = up;
    input.wheel = wheel;
    return input;
}

std::vector<ModelDevice> devices() {
    return {{{-1200, -1000, 0, 0}, 1000, false},
            {{0, 0, 1920, 1080}, 1000, false},
            {{1920, -400, 3440, 600}, 1000, false}};
}

InputModel model() {
    return {devices(), {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080}};
}

void independent_positions_and_mapping() {
    auto engine = model();
    const auto original_b = engine.position(1);
    const auto original_c = engine.position(2);
    const auto a = engine.apply(sample(0, 1, 50, 80));
    check(a.status == SampleStatus::accepted && a.position.x == -550 &&
              a.position.y == -420, "relative motion on negative monitor");
    check(engine.position(1).x == original_b.x && engine.position(2).y == original_c.y,
          "other physical devices retain their state");
    const auto b = engine.apply(sample(1, 1, 100, -30));
    check(b.position.x == original_b.x + 100 && b.position.y == original_b.y - 30,
          "second mouse moves independently");
    auto absolute = sample(2, 1);
    absolute.absolute = true;
    absolute.virtual_desktop = true;
    absolute.motion = {65535, 0};
    const auto c = engine.apply(absolute);
    check(contains(devices()[2].bounds, c.position) &&
          c.position.x == 3439 && c.position.y == -400,
          "absolute virtual desktop motion is clamped to mapped monitor");
    check(engine.apply(sample(0, 1, 5, 5)).status == SampleStatus::duplicate,
          "duplicate sequence rejected");
    check(engine.apply(sample(0, 0, 5, 5)).status == SampleStatus::accepted,
          "sequence zero is accepted for live Raw Input without a sequence");
    check(engine.apply(sample(0, 1, 5, 5)).status == SampleStatus::duplicate,
          "unsequenced input does not alter replay sequence");
    check(engine.apply(sample(0, 2)).status == SampleStatus::accepted,
          "next ordered packet accepted");
    check(engine.apply(sample(0, 1)).status == SampleStatus::out_of_order,
          "old packet rejected");
}

void native_seed_respects_monitor_assignment() {
    auto engine = model();
    engine.seed_positions({1919, 0}, {0, 0, 1920, 1080});
    const auto a = engine.position(0);
    const auto b = engine.position(1);
    const auto c = engine.position(2);
    check(a.x == -1 && a.y == -1000 && b.x == 1919 && b.y == 0 &&
              c.x == 3439 && c.y == -400, "all cursors start at equivalent monitor coordinates");
    const auto moved = engine.apply(sample(2, 1, -10, 13));
    check(moved.position.x == 3429 && moved.position.y == -387 && engine.position(1).x == b.x,
          "first physical move starts at the seed without moving another cursor");
}

void scaling_buttons_and_topology() {
    auto configs = devices();
    configs[0].sensitivity_milli = 1500;
    configs[1].sensitivity_milli = 500;
    configs[2].swap_buttons = true;
    InputModel engine(configs, {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080});
    const auto start_a = engine.position(0);
    const auto start_b = engine.position(1);
    engine.apply(sample(0, 1, 1, 1));
    engine.apply(sample(0, 2, 1, 1));
    check(engine.position(0).x == start_a.x + 3 &&
          engine.position(0).y == start_a.y + 3, "fractional sensitivity residual");
    engine.apply(sample(1, 1, 1, 1));
    check(engine.position(1).x == start_b.x, "subpixel movement retained");
    engine.apply(sample(1, 2, 1, 1));
    check(engine.position(1).x == start_b.x + 1, "subpixel movement accumulates");
    const auto right = engine.apply(sample(2, 1, 0, 0, button_bit(Button::left)));
    check(right.frame.down == button_bit(Button::right), "per-device button inversion");
    engine.commit(2, right.dispatch, right.dispatch.count);
    check(engine.release_all().count == 1, "synthetic button held after commitment");

    engine.set_bounds(0, {-300, -300, 0, 0});
    check(contains({-300, -300, 0, 0}, engine.position(0)), "monitor resize clamps position");
    engine.set_desktop({-300, -300, 1920, 1080}, {0, 0, 1920, 1080});
    const auto release = engine.disconnect(2);
    check(release.count == 1, "unplug during drag requests button release");
    engine.commit(2, release, release.count);
    check(engine.release_all().count == 0, "synthetic button state cleared");
    check(engine.apply(sample(2, 2, 2, 2)).status == SampleStatus::disconnected,
          "unplugged device input rejected");
    engine.reconnect(2);
    check(engine.apply(sample(2, 1, 1, 1)).status == SampleStatus::accepted,
          "reconnected device begins a new sequence epoch");
    // The model operates in physical pixels. Scale percentages belong to the
    // Win32 topology adapter, so a 150% display still has its true pixel bounds.
    check(engine.position(2).x > 1920, "physical pixel coordinate contract");
}

void per_device_region_policy() {
    constexpr Bounds first{0, 0, 100, 100};
    constexpr Bounds second{100, 0, 200, 100};
    auto configs = std::vector<ModelDevice>{{first, 1000, false, {first, second}},
                                             {first, 1000, false, {first}},
                                             {second, 1000, false, {first, second}}};
    InputModel engine(configs, {0, 0, 200, 100}, first);
    engine.seed_positions({150, 40}, second);
    check(engine.position(0).x == 150 && engine.position(1).x == 50,
          "free policy seeds at native coordinate while restricted policy projects home");
    engine.seed_positions({90, 40}, first);
    check(engine.position(0).x == 90 && engine.position(1).x == 90,
          "two physical devices may begin on the same monitor");
    check(engine.apply(sample(0, 1, 30, 0)).position.x == 120,
          "free mouse crosses into adjacent permitted monitor");
    check(engine.apply(sample(1, 1, 30, 0)).position.x == 99,
          "restricted mouse remains on its monitor");
    check(engine.position(0).x == 120 && engine.position(1).x == 99,
          "mouse positions remain independent on shared and separate displays");
    engine.set_allowed(1, {first, second});
    check(engine.apply(sample(1, 2, 30, 0)).position.x == 129,
          "live permission update enables crossing without resetting position");
    engine.set_allowed(0, {first});
    check(engine.position(0).x == 99,
          "live permission reduction clamps existing cursor to nearest allowed pixel");
    auto absolute = sample(2, 1);
    absolute.absolute = true;
    absolute.virtual_desktop = true;
    absolute.motion = {0, 0};
    check(engine.apply(absolute).position.x == 0,
          "absolute device motion uses nearest allowed region rather than home bounds");
}

void concurrency_and_failures() {
    ReplayEngine replay(devices(), {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080});
    const auto left = button_bit(Button::left);
    std::vector<TraceRecord> trace;
    auto add_sample = [&trace](std::uint64_t time, InputSample input) {
        TraceRecord record;
        record.time_us = time;
        record.sample = input;
        record.sample.time_us = time;
        trace.push_back(record);
    };
    add_sample(0, sample(0, 1, 3, 0, left));
    add_sample(1, sample(1, 1, 5, 4, left, 0, 120));
    add_sample(1, sample(2, 1, -4, 7));
    add_sample(2, sample(0, 2, 2, 0, 0, left));
    add_sample(3, sample(1, 2, 0, 0, 0, 0, -120));
    add_sample(4, sample(1, 2, 10, 0));
    add_sample(5, sample(1, 1, 10, 0));
    trace.push_back({TraceKind::dispatch_partial, 6, {}, 0, {}, {}, 1});
    add_sample(7, sample(2, 2, 0, 0, left));
    add_sample(8, sample(2, 3, 0, 0, left));
    trace.push_back({TraceKind::disconnect, 9, {}, 2});
    trace.push_back({TraceKind::dispatch_fail, 10});
    add_sample(11, sample(2, 4, 0, 0, 0, left));
    trace.push_back({TraceKind::hook_lost, 12});
    add_sample(13, sample(0, 3, 9, 0));
    add_sample(14, sample(2, 5, 1, 0));
    trace.push_back({TraceKind::reconnect, 15, {}, 2});
    add_sample(16, sample(2, 1, 1, 0));
    trace.push_back({TraceKind::bounds, 17, {}, 0, {-300, -300, 0, 0}});
    trace.push_back({TraceKind::desktop, 18, {}, 0, {-300, -300, 3440, 1080},
                     {0, 0, 1920, 1080}});
    replay.run(trace);
    const auto stats = replay.stats();
    check(stats.accepted == 9 && stats.duplicate == 1 &&
              stats.out_of_order == 1 && stats.disconnected == 2,
          "acceptance and ordering under concurrent events");
    check(stats.contention == 1, "click and scroll contender rejected during drag");
    check(stats.release_attempts >= 1 && !stats.hook_available && stats.fault_events == 3,
          "faults and unplug trigger safe model release");
    ReplayEngine second(devices(), {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080});
    second.run(trace);
    check(second.stats().digest == stats.digest, "replay digest is deterministic");

    std::stringstream encoded;
    write_trace(encoded, trace);
    const auto decoded = parse_trace(encoded);
    check(decoded.size() == trace.size(), "trace text round trip count");
    ReplayEngine decoded_run(devices(), {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080});
    decoded_run.run(decoded);
    check(decoded_run.stats().digest == stats.digest, "trace text round trip behavior");
}

void malformed_input() {
    for (const auto& trace : {
             "0 sample 0 1 0 0 1 1 0 0 0\n",
             "2 hook_lost\n1 hook_lost\n",
             "0 bounds 1 5 5 5 8\n",
             "0 unknown\n",
             "0 sample 0 1 2 0 0 0 0 0 0 0\n",
             "0 sample 0 1 0 0 0 0 32 0 0 0\n",
         }) {
        std::istringstream input(trace);
        try {
            static_cast<void>(parse_trace(input));
            check(false, "malformed trace rejected");
        } catch (const std::invalid_argument&) {
        }
    }
    std::istringstream limited("0 hook_lost\n1 hook_lost\n");
    try {
        static_cast<void>(parse_trace(limited, 1));
        check(false, "trace capacity enforced");
    } catch (const std::length_error&) {
    }
    auto configs = devices();
    configs[0].sensitivity_milli = 10000;
    InputModel overflow(configs, {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080});
    const Point original = overflow.position(0);
    try {
        static_cast<void>(overflow.apply(sample(0, 1, 3,
            (std::numeric_limits<int>::max)())));
        check(false, "oversized scaled delta rejected");
    } catch (const std::overflow_error&) {
    }
    check(overflow.position(0).x == original.x && overflow.position(0).y == original.y,
          "overflow leaves position unchanged");
    check(overflow.apply(sample(0, 1, 1, 1)).status == SampleStatus::accepted,
          "failed sample does not consume its sequence");
}

void polling_benchmark() {
    constexpr std::uint32_t rates[]{125, 500, 1000, 4000, 8000};
    for (const auto rate : rates) {
        ReplayEngine engine(devices(), {-1200, -1000, 3440, 1080}, {0, 0, 1920, 1080});
        const auto begin = std::chrono::steady_clock::now();
        for (std::uint64_t index = 0; index < rate; ++index) {
            for (std::size_t device = 0; device < 3; ++device) {
                TraceRecord record;
                record.time_us = index * 1000000 / rate;
                record.sample = sample(device, index + 1, (index & 1) ? -2 : 2, 1);
                engine.apply(record);
            }
        }
        const auto elapsed = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - begin).count();
        check(engine.stats().accepted == 3ull * rate && engine.stats().duplicate == 0,
              "polling stress accepts every ordered device event");
        std::cout << rate << " Hz x 3 sources: " << 3ull * rate
                  << " deterministic packets in " << elapsed << " ms\n";
    }
}

}  // namespace

int main() {
    independent_positions_and_mapping();
    native_seed_respects_monitor_assignment();
    scaling_buttons_and_topology();
    per_device_region_policy();
    concurrency_and_failures();
    malformed_input();
    polling_benchmark();
    std::cout << "Replay tests passed.\n";
}
