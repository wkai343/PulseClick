module;

#include <cstdint>
#include <deque>
#include <limits>
#include <random>

export module pulse.engine;

export namespace pulse {

using Time = std::int64_t; // CLOCK_MONOTONIC, microseconds
inline constexpr Time second = 1'000'000;
inline constexpr Time never = std::numeric_limits<Time>::max();

struct Options {
    bool multiply = false;
    int cps = 12;
    int jitter = 0;
    int threshold = 5;
    int factor = 2;
    bool limitEnabled = false;
    int limit = 20;

    auto normalize() -> void;
    auto operator==(const Options &) const -> bool = default;
};

struct Stats {
    int physical = 0;
    int generated = 0;
    std::uint64_t total = 0;
    auto operator==(const Stats &) const -> bool = default;
};

enum class Edge { None, Press, Release };

// All times are supplied by the caller. The planner never opens input devices.
class Engine {
public:
    explicit Engine(Options options, Time start, unsigned seed = std::random_device{}());

    // Call only for state transitions of the selected physical mouse button.
    auto physical(bool down, Time time) -> Edge;
    auto setPaused(bool paused, Time now) -> Edge;
    auto tick(Time now) -> Edge;
    auto deadline() const -> Time;
    auto stats(Time now) -> Stats;

private:
    auto prune(Time now) -> void;
    auto atLimit() const -> bool;
    auto jittered(Time interval) -> Time;
    auto release() -> Edge;

    Options config;
    std::mt19937 rng;
    std::deque<Time> physicalTimes;
    std::deque<Time> outputTimes;
    std::uint64_t total = 0;
    bool held = false;
    bool emitting = false;
    int pending = 0;
    Time next = never;
    Time up = never;
    Time activeSince; // Ignore taps begun before the last resume. Never while paused.
    Time pressedAt = 0;
    Time gap = 80'000;
    Time spacing = 0;
};

} // namespace pulse
