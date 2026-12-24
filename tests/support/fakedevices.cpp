module;

#include <QString>
#include <atomic>
#include <expected>
#include <linux/input.h>
#include <unistd.h>
#include <vector>

module pulse.devices;
import pulse.engine;
import pulse.test.simulation;

namespace pulse {
using namespace test;

VirtualMouse::~VirtualMouse() = default;

auto Devices::open(bool right, VirtualMouse *mouse) -> DeviceResult
{
    detectedCount = 1;
    if (mouse) {
        simulatedRight = right;
        button = right ? BTN_RIGHT : BTN_LEFT;
        input_event stale;
        while (::read(events[right][0], &stale, sizeof(stale)) > 0) {}
    }
    inputs.push_back({events[right][0], simulatedHeld[right].load()});
    if (failOpen[right])
        return std::unexpected(QStringLiteral("模拟权限不足"));
    return {};
}

auto Devices::writeEdge(Edge edge) -> DeviceResult
{
    if (edge == Edge::Press && failNextPress[button == BTN_RIGHT].exchange(false))
        return std::unexpected(QStringLiteral("模拟虚拟鼠标写入失败"));
    pressing = edge == Edge::Press;
    if (pressing) {
        ++sent[button == BTN_RIGHT];
        ++presses;
    } else if (edge == Edge::Release) {
        ++released[button == BTN_RIGHT];
        ++releases;
    }
    return {};
}

Devices::~Devices()
{
    (void)release();
}

} // namespace pulse
