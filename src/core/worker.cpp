module;

#include <QThread>
#if __has_include(<QtCore/qtmochelpers.h>)
#include <QtCore/qtmochelpers.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <deque>
#include <expected>
#include <linux/input.h>
#include <mutex>
#include <optional>
#include <poll.h>
#include <ranges>
#include <span>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>
#include <vector>

module pulse.worker;
import pulse.devices;
import pulse.engine;

namespace pulse {
namespace {
auto clockUs(clockid_t clock = CLOCK_MONOTONIC) -> Time
{
    timespec t{};
    clock_gettime(clock, &t);
    return t.tv_sec * second + t.tv_nsec / 1000;
}

// Each side has a filtered evdev stream, even on mice with both buttons.
// Opening a second side snapshots the *current* physical button state and
// never reopens the first side's stream or restarts its timing window.
struct Run {
    Devices io;
    std::optional<Engine> engine;
    int held = 0;
    Time begin = 0;
    Time report = 0;
    Stats last;
    std::size_t firstFd = 0;

    [[nodiscard]] auto input(bool right, std::span<const pollfd> fds) -> DeviceResult
    {
        const auto selected = right ? BTN_RIGHT : BTN_LEFT;
        const auto watched = fds.subspan(firstFd, io.inputs.size());
        for (auto [mouse, fd] : std::views::zip(io.inputs, watched)) {
            const auto flags = fd.revents;
            if (flags & (POLLHUP | POLLERR | POLLNVAL))
                return std::unexpected(QStringLiteral("鼠标连接已断开，请重新连接后启动"));
            if (!(flags & POLLIN))
                continue;
            std::array<input_event, 64> batch;
            const auto bytes = ::read(mouse.fd, batch.data(), sizeof(batch));
            if (bytes < 0 && (errno == EAGAIN || errno == EINTR))
                continue;
            if (bytes <= 0 || bytes % sizeof(input_event))
                return std::unexpected(QStringLiteral("无法读取鼠标，已停止"));
            const auto size = std::size_t(bytes) / sizeof(input_event);
            for (std::size_t k = 0; k < size; ++k) {
                const auto &ev = batch[k];
                if (ev.type == EV_SYN && ev.code == SYN_DROPPED)
                    return std::unexpected(QStringLiteral("鼠标事件丢失，已停止，请重新启动"));
                if (ev.type != EV_KEY || (ev.value != 0 && ev.value != 1)
                    || ev.code != selected || mouse.held == bool(ev.value))
                    continue;
                mouse.held = ev.value;
                held += ev.value ? 1 : -1;
                if (ev.value ? held != 1 : held != 0)
                    continue;
                const Time timestamp = Time(ev.input_event_sec) * second + ev.input_event_usec;
                const auto edge = engine->physical(held > 0, std::clamp(timestamp, begin, clockUs()));
                if (edge != Edge::None) {
                    if (auto result = io.writeEdge(edge); !result)
                        return result;
                }
            }
        }
        return {};
    }
};
} // namespace

Worker::Worker(VirtualMouse &mouse)
    : output(mouse), interrupt(eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC))
{
}

Worker::~Worker()
{
    if (isRunning()) {
        post({Action::Quit});
        wait();
    }
    if (available())
        ::close(interrupt);
}

auto Worker::post(Command command) -> void
{
    std::lock_guard lock(mutex);
    commands.push_back(command);
    pending = true;
    const std::uint64_t value = 1;
    while (::write(interrupt, &value, sizeof(value)) < 0 && errno == EINTR) {}
}

auto Worker::takeCommands() -> std::deque<Command>
{
    std::lock_guard lock(mutex);
    std::uint64_t value;
    while (::read(interrupt, &value, sizeof(value)) < 0 && errno == EINTR) {}
    std::deque<Command> batch;
    commands.swap(batch);
    pending = false;
    return batch;
}

auto Worker::startButton(bool right, Options options) -> void
{
    if (!isRunning())
        start();
    post({Action::Start, right, options});
}

auto Worker::setPaused(bool paused) -> void
{
    // Use the same clock as evdev, even if the worker processes the command later.
    post({.action = paused ? Action::Pause : Action::Resume, .time = clockUs()});
}

auto Worker::stopButton(bool right) -> void
{
    post({Action::Stop, right});
}

auto Worker::stopAll() -> void
{
    if (isRunning())
        post({Action::StopAll});
}

auto Worker::run() -> void
{
    std::array<std::optional<Run>, 2> sides;
    std::vector<pollfd> fds;
    Time sleepOffset = 0;
    // Always report errors via stopped. Only a single-button stop needs to
    // propagate a failed release to the other button as well.
    auto finish = [&](bool right, const DeviceResult &cause = {}, const QString &reason = {}) -> DeviceResult {
        auto &side = sides[right];
        if (!side)
            return {};
        auto released = side->io.release();
        const auto total = side->last.total;
        side.reset(); // Release this button and its inputs before reporting idle.
        // A cleanup failure must not mask the original device error.
        const auto &result = cause ? released : cause;
        emit stopped(right, result ? QString{} : result.error(), reason, total);
        return released;
    };
    auto interruptBoth = [&](const DeviceResult &cause, const QString &reason = {}) {
        // A shared device fault or suspend also invalidates starts waiting in the UI.
        emit interrupted();
        for (bool right : {false, true})
            (void)finish(right, cause, reason);
    };

    for (;;) {
        if (pending) {
            for (const auto &command : takeCommands()) {
                if (command.action == Action::Quit)
                    return;
                if (command.action == Action::Pause || command.action == Action::Resume) {
                    for (auto &side : sides) {
                        if (!side)
                            continue;
                        const auto edge = side->engine->setPaused(command.action == Action::Pause, command.time);
                        if (edge == Edge::None)
                            continue;
                        if (const auto result = side->io.writeEdge(edge); !result) {
                            interruptBoth(result);
                            break;
                        }
                    }
                    continue;
                }
                if (command.action == Action::StopAll) {
                    (void)finish(false);
                    (void)finish(true);
                    continue;
                }
                const bool right = command.right;
                if (command.action == Action::Stop) {
                    if (const auto result = finish(right); !result)
                        interruptBoth(result);
                    continue;
                }
                if (sides[right])
                    continue;
                const bool first = !sides[!right];
                auto &side = sides[right].emplace();
                if (const auto result = side.io.open(right, &output); !result) {
                    (void)finish(right, result);
                    continue;
                }
                if (std::any_of(side.io.inputs.begin(), side.io.inputs.end(),
                                [](const Mouse &mouse) { return mouse.held; })) {
                    (void)finish(right, {}, QStringLiteral("请松开所选鼠标按键后再启动"));
                    continue;
                }
                side.begin = side.report = clockUs();
                if (first)
                    sleepOffset = clockUs(CLOCK_BOOTTIME) - side.begin;
                side.engine.emplace(command.options, side.begin);
                emit ready(right, side.io.readable());
            }
        }

        // With both sides idle, block on the command fd with no input handles.
        fds.clear();
        fds.push_back({interrupt, POLLIN, 0});
        Time wake = never;
        for (auto &side : sides) {
            if (!side)
                continue;
            side->firstFd = fds.size();
            for (const auto &mouse : side->io.inputs)
                fds.push_back({mouse.fd, POLLIN, 0});
            wake = std::min({wake, side->report, side->engine->deadline()});
        }
        const Time delay = std::max<Time>(0, wake - clockUs());
        const timespec timeout{delay / second, (delay % second) * 1000};
        const int rc = ppoll(fds.data(), fds.size(), wake == never ? nullptr : &timeout, nullptr);
        if (rc < 0) {
            if (errno != EINTR)
                interruptBoth(std::unexpected(QStringLiteral("读取鼠标事件时出错，已停止")));
            continue;
        }
        if (fds.front().revents || pending)
            continue;
        if (clockUs(CLOCK_BOOTTIME) - clockUs() > sleepOffset + 250'000) {
            interruptBoth({}, QStringLiteral("系统从休眠中恢复，已停止"));
            continue;
        }

        // Always service commands and real input before either timer.
        for (bool right : {false, true}) {
            if (auto &side = sides[right]; side) {
                if (const auto result = side->input(right, fds); !result) {
                    interruptBoth(result);
                    break;
                }
            }
        }
        for (bool right : {false, true}) {
            auto &side = sides[right];
            if (!side || pending)
                continue;
            const auto now = clockUs();
            const auto edge = side->engine->tick(now);
            if (edge != Edge::None) {
                if (const auto result = side->io.writeEdge(edge); !result) {
                    interruptBoth(result);
                    break;
                }
            }
            if (now >= side->report || edge == Edge::Press) {
                const auto stats = side->engine->stats(now);
                if (stats != side->last) {
                    emit sample(right, stats.physical, stats.generated, stats.total);
                    side->last = stats;
                }
                side->report = now + 50'000;
            }
        }
    }
}

} // namespace pulse

#include "worker.moc"
