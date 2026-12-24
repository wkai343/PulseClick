module;

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <expected>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

module pulse.devices;
import pulse.engine;

namespace pulse {
namespace {

constexpr auto deviceName = "PulseClick Virtual Mouse";
using KeyMap = std::array<unsigned char, (KEY_CNT + 7) / 8>;

auto bit(const KeyMap &map, unsigned key) -> bool
{
    return map.at(key / 8) & (1U << (key % 8));
}

auto readSysfs(const QString &path) -> QByteArray
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().simplified() : QByteArray{};
}

// Kernel sysfs represents a bitmap as space-separated, native-long hex words,
// most significant first. Filter before opening any event node.
auto hasCapability(const QByteArray &bitmap, unsigned code) -> bool
{
    const auto fields = bitmap.split(' ');
    constexpr unsigned wordBits = sizeof(unsigned long) * 8;
    const auto index = fields.size() - 1 - int(code / wordBits);
    if (index < 0)
        return false;
    return fields.at(index).toULong(nullptr, 16) & (1UL << (code % wordBits));
}

auto physicalMouse(const QString &name, unsigned key) -> bool
{
    const QString path = QFileInfo("/sys/class/input/" + name + "/device").canonicalFilePath();
    if (path.isEmpty() || path.startsWith("/sys/devices/virtual/input/"))
        return false;
    const auto rel = readSysfs(path + "/capabilities/rel");
    if (!hasCapability(rel, REL_X) || !hasCapability(rel, REL_Y))
        return false;
    return hasCapability(readSysfs(path + "/capabilities/key"), key)
        && readSysfs(path + "/name") != deviceName;
}

auto allowSelectedButton(int fd, unsigned button) -> bool
{
    KeyMap mask{};
    mask[button / 8] = 1U << (button % 8);
    input_mask filter{EV_KEY, std::uint32_t(mask.size()), reinterpret_cast<uintptr_t>(mask.data())};
    if (ioctl(fd, EVIOCSMASK, &filter) < 0)
        return false;
    // Ignore motion, wheel and scan data even for high-polling-rate mice.
    for (auto type : {EV_REL, EV_ABS, EV_MSC}) {
        input_mask none{std::uint32_t(type), 0, 0};
        if (ioctl(fd, EVIOCSMASK, &none) < 0)
            return false;
    }
    return true;
}

auto failure(const QString &msg) -> std::unexpected<QString>
{
    const int reason = errno;
    return std::unexpected(msg + QStringLiteral("（%1）").arg(QString::fromLocal8Bit(std::strerror(reason))));
}

} // namespace

auto Devices::open(bool right, VirtualMouse *mouse) -> DeviceResult
{
    button = right ? BTN_RIGHT : BTN_LEFT;
    const QDir devices("/sys/class/input");
    static const QRegularExpression eventName("^event[0-9]+$");
    for (const auto &name : devices.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!eventName.match(name).hasMatch() || !physicalMouse(name, button))
            continue;
        ++detectedCount;
        const QByteArray path = QFile::encodeName("/dev/input/" + name);
        const int fd = ::open(path.constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd == -1)
            continue;

        KeyMap supported{}, state{};
        input_id id{};
        int clock = CLOCK_MONOTONIC;
        // Re-check the opened node in case a device was replaced during enumeration.
        if (ioctl(fd, EVIOCGID, &id) < 0 || id.bustype == BUS_VIRTUAL
            || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(supported)), supported.data()) < 0
            || !bit(supported, button) || !allowSelectedButton(fd, button)
            || ioctl(fd, EVIOCSCLOCKID, &clock) < 0
            || ioctl(fd, EVIOCGKEY(sizeof(state)), state.data()) < 0) {
            ::close(fd);
            continue;
        }
        inputs.push_back({fd, bit(state, button)});
    }
    if (inputs.empty()) {
        return std::unexpected(detectedCount ? QStringLiteral("无法读取鼠标，请检查 /dev/input/event* 权限")
                                             : QStringLiteral("未找到支持所选按键的实体鼠标"));
    }
    VirtualMouse probe;
    auto &device = mouse ? *mouse : probe;
    if (auto result = device.prepare(!mouse); !result) {
        device.reset();
        return result;
    }
    output = mouse;
    return {};
}

auto VirtualMouse::prepare(bool probe) -> DeviceResult
{
    if (created)
        return {};
    fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0 && errno == ENOENT)
        fd = ::open("/dev/input/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return failure(QStringLiteral("无法打开 /dev/uinput"));

    uinput_setup setup{};
    setup.id = {BUS_VIRTUAL, 0x1209, 0x5055, 1};
    qstrncpy(setup.name, deviceName, sizeof(setup.name));
    if (ioctl(fd, UI_SET_EVBIT, EV_KEY) < 0 || ioctl(fd, UI_SET_KEYBIT, BTN_LEFT) < 0
        || ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT) < 0
        || ioctl(fd, UI_SET_EVBIT, EV_REL) < 0 || ioctl(fd, UI_SET_RELBIT, REL_X) < 0
        || ioctl(fd, UI_SET_RELBIT, REL_Y) < 0 || ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_POINTER) < 0
        || ioctl(fd, UI_DEV_SETUP, &setup) < 0)
        return failure(QStringLiteral("无法配置 uinput 虚拟鼠标"));

    if (!probe) {
        if (ioctl(fd, UI_DEV_CREATE) < 0)
            return failure(QStringLiteral("创建虚拟鼠标失败"));
        created = true;
    }
    return {};
}

auto Devices::writeEdge(Edge edge) -> DeviceResult
{
    if (edge == Edge::None)
        return {};
    if (!output || !output->created)
        return std::unexpected(QStringLiteral("虚拟鼠标尚未就绪"));
    const bool pressed = edge == Edge::Press;
    input_event events[2]{};
    events[0].type = EV_KEY;
    events[0].code = button;
    events[0].value = pressed;
    events[1].type = EV_SYN;
    events[1].code = SYN_REPORT;
    if (pressed)
        pressing = true;
    ssize_t bytes;
    do {
        bytes = ::write(output->fd, events, sizeof(events));
    } while (bytes < 0 && errno == EINTR);
    if (bytes != sizeof(events)) {
        if (bytes >= 0)
            errno = EIO;
        const auto error = failure(QStringLiteral("虚拟鼠标写入失败，已停止"));
        output->reset();
        pressing = false;
        return error;
    }
    pressing = pressed;
    return {};
}

Devices::~Devices()
{
    (void)release(); // Best effort during teardown. The worker reports normal release failures.
    for (const auto &mouse : inputs)
        ::close(mouse.fd);
}

auto VirtualMouse::reset() -> void
{
    if (created)
        ioctl(fd, UI_DEV_DESTROY);
    if (fd != -1)
        ::close(fd);
    fd = -1;
    created = false;
}

VirtualMouse::~VirtualMouse()
{
    reset();
}

} // namespace pulse
