module;

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>

module pulse.engine;

namespace pulse {

auto Options::normalize() -> void
{
    cps = std::clamp(cps, 1, 100);
    jitter = std::clamp(jitter, 0, 50);
    threshold = std::clamp(threshold, 1, 30);
    factor = std::clamp(factor, 2, 5);
    limit = std::clamp(limit, 1, 100);
}

Engine::Engine(Options options, Time start, unsigned seed) : config(options), rng(seed), activeSince(start)
{
    config.normalize();
    if (!config.multiply) {
        spacing = std::llround(double(second) / config.cps);
        next = start;
    }
}

auto Engine::prune(Time now) -> void
{
    // Half-open window (now - 1 s, now]. A slow stream cannot accumulate forever.
    for (auto *window : {&physicalTimes, &outputTimes}) {
        while (!window->empty() && window->front() <= now - second)
            window->pop_front();
    }
    if (config.multiply && physicalTimes.size() < std::size_t(config.threshold)) {
        pending = 0;
        next = never;
    }
}

auto Engine::atLimit() const -> bool
{
    return config.limitEnabled && physicalTimes.size() + outputTimes.size() >= std::size_t(config.limit);
}

auto Engine::jittered(Time interval) -> Time
{
    if (config.jitter == 0)
        return interval;
    const Time deviation = interval * config.jitter / 100;
    return interval + std::uniform_int_distribution<Time>(-deviation, deviation)(rng);
}

auto Engine::release() -> Edge
{
    if (!emitting)
        return Edge::None;
    emitting = false;
    up = never;
    return Edge::Release;
}

auto Engine::setPaused(bool paused, Time now) -> Edge
{
    if (paused == (activeSince == never))
        return Edge::None;
    activeSince = paused ? never : now;
    pending = 0;
    next = !paused && !config.multiply && !held ? now + jittered(spacing) : never;
    return release();
}

auto Engine::physical(bool down, Time now) -> Edge
{
    prune(now);
    if (held == down)
        return Edge::None;
    held = down;
    if (down) {
        // Never inject while a person is holding the button or dragging.
        pressedAt = now;
        gap = physicalTimes.empty() ? 80'000 : now - physicalTimes.back();
        pending = 0;
        next = never;
        return release();
    }

    // Track holds even while paused, but exclude clicks on the controls,
    // including evdev events still queued when the pointer left the window.
    if (!config.multiply && activeSince != never)
        next = std::max(now, activeSince) + jittered(spacing);
    if (pressedAt < activeSince || (config.multiply && now - pressedAt > 250'000))
        return Edge::None;

    physicalTimes.push_back(now);
    if (config.multiply && physicalTimes.size() >= std::size_t(config.threshold)
        && (!config.limitEnabled || config.limit > config.threshold)) {
        // The real click was already delivered. Only fill the free time after
        // its release, with a short bounded tail and no catch-up bursts.
        pending = config.factor - 1;
        spacing = std::clamp<Time>(gap / config.factor, 4'000, 60'000 / pending);
        next = now + jittered(spacing);
    }
    return Edge::None;
}

auto Engine::deadline() const -> Time
{
    return std::min(up, next);
}

auto Engine::tick(Time now) -> Edge
{
    prune(now);
    if (emitting) {
        if (now < up)
            return Edge::None;
        // If scheduling was delayed, keep a gap after the release.
        if (next != never && next < now + 1'000)
            next = now + 1'000;
        return release();
    }
    if (held || now < next)
        return Edge::None;

    // Check at the scheduled press, not at the preceding release. An earlier
    // pulse can leave the rolling window between those two instants. Drop a
    // blocked burst altogether instead of queuing it for a future free slot.
    if (config.multiply && atLimit()) {
        pending = 0;
        next = never;
        return Edge::None;
    }
    emitting = true;
    outputTimes.push_back(now);
    ++total;
    up = now + (config.multiply ? 1'000 : std::clamp<Time>(spacing / 5, 1'000, 6'000));
    if (config.multiply && --pending <= 0) {
        next = never;
    } else {
        const Time interval = jittered(spacing);
        // Keep ordinary scheduler latency from accumulating in fixed mode.
        next = (config.multiply || now - next > interval / 4 ? now : next) + interval;
    }
    return Edge::Press;
}

auto Engine::stats(Time now) -> Stats
{
    prune(now);
    return {int(physicalTimes.size()), int(outputTimes.size()), total};
}

} // namespace pulse
