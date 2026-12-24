module;

#include <QString>

#include <cstdint>
#include <expected>
#include <vector>

export module pulse.devices;
import pulse.engine;

export namespace pulse {

using DeviceResult = std::expected<void, QString>;

struct Mouse {
    int fd;
    bool held;
};

// The compositor can discover the output before the first hotkey press.
// Only one worker uses it at a time. Physical input handles remain per run.
class VirtualMouse {
public:
    VirtualMouse() = default;
    ~VirtualMouse();
    VirtualMouse(const VirtualMouse &) = delete;
    auto operator=(const VirtualMouse &) -> VirtualMouse & = delete;

private:
    friend class Devices;
    [[nodiscard]] auto prepare(bool probe) -> DeviceResult;
    auto reset() -> void;
    int fd = -1;
    bool created = false;
};

class Devices {
public:
    Devices() = default;
    ~Devices();
    Devices(const Devices &) = delete;
    auto operator=(const Devices &) -> Devices & = delete;

    // Without an output, validate uinput setup without creating a device.
    [[nodiscard]] auto open(bool right, VirtualMouse *mouse = nullptr) -> DeviceResult;
    [[nodiscard]] auto writeEdge(Edge edge) -> DeviceResult;
    [[nodiscard]] auto release() -> DeviceResult { return pressing ? writeEdge(Edge::Release) : DeviceResult{}; }

    // Keep the scan counts available even when uinput setup fails.
    auto detected() const -> int { return detectedCount; }
    auto readable() const -> int { return int(inputs.size()); }
    std::vector<Mouse> inputs;

private:
    int detectedCount = 0;
    VirtualMouse *output = nullptr;
    std::uint16_t button = 0;
    bool pressing = false;
};

} // namespace pulse
