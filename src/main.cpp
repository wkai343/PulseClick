#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSettings>
#include <QTextStream>
#include <QTimer>
#include <QWindow>

#include <expected>

import pulse.controller;
import pulse.devices;
import pulse.hotkeys;
import pulse.install;
import pulse.portal;
import pulse.tray;

namespace {
using pulse::appId;
constexpr auto windowPath = "/io/github/pulseclick/PulseClick";
constexpr auto windowInterface = "io.github.pulseclick.PulseClick.Window";

auto uninstallFromCommandLine() -> pulse::InstallResult
{
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered(appId).value()) {
        if (auto check = pulse::checkUninstallPaths(); !check)
            return check;
        auto message = QDBusMessage::createMethodCall(appId, windowPath, windowInterface, "ReleaseShortcuts");
        message.setAutoStartService(false);
        message << QSettings().fileName();
        const QDBusReply<void> released = bus.call(message, QDBus::Block, 2000);
        if (!released.isValid() && released.error().type() != QDBusError::ServiceUnknown)
            return std::unexpected(QStringLiteral("无法关闭正在运行的快捷键会话，请退出 PulseClick 后重试。"));
    }
    return pulse::uninstallForUser();
}

auto reportPortalProbe() -> void
{
    QTextStream out(stdout);
    out << "GlobalShortcuts 会话和列表查询成功。尚未验证绑定或触发，也未注册按键。" << Qt::endl;
    // More than one implementation may run at once. This is a diagnostic
    // for the CLI, never used to select a backend or block a request.
    auto *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return;
    const auto running = bus->registeredServiceNames();
    const auto available = bus->activatableServiceNames();
    if (!running.isValid() || !available.isValid())
        return;
    const QString provider = "org.gnome.Settings.GlobalShortcutsProvider";
    if (running.value().contains("org.freedesktop.impl.portal.desktop.gnome")
        && !running.value().contains(provider) && !available.value().contains(provider)
        && !running.value().contains("org.gnome.Shell"))
        out << "当前缺少 GNOME Shell 和 " << provider
            << "。若请求交给 GNOME Portal，绑定会失败。" << Qt::endl;
}
}

// The launcher can present a window or release a session during uninstall.
// Neither starting a click task nor deleting files is exposed on D-Bus.
class WindowActivation final : public QObject {
    Q_OBJECT
public:
    explicit WindowActivation(pulse::Controller &controller) : control(controller) {}

public slots:
    Q_SCRIPTABLE auto Present(bool mini) -> void
    {
        if (mini)
            control.showMini();
        else
            control.showMain();
    }

    Q_SCRIPTABLE auto ReleaseShortcuts(const QString &settingsFile) -> void
    {
        if (settingsFile != QSettings().fileName())
            return;
        control.stop();
        control.hotkeys()->resetForUninstall();
    }

private slots:
    auto pauseOnLock(bool active) -> void {
        if (active)
            control.stop();
    }

private:
    pulse::Controller &control;
};

auto main(int argc, char *argv[]) -> int
{
    QCoreApplication::setOrganizationName("PulseClick");
    QCoreApplication::setApplicationName("PulseClick");
    QCoreApplication::setApplicationVersion(PULSE_VERSION);

    const QString arg = argc == 2 ? QString::fromLocal8Bit(argv[1]) : QString{};
    if (argc > 1 && arg != "--mini") {
        QCoreApplication app(argc, argv);
        if (arg == "--license") {
            QFile license(":/install/LICENSE");
            if (!license.open(QIODevice::ReadOnly)) {
                QTextStream(stderr) << "无法读取内置许可证。" << Qt::endl;
                return 1;
            }
            QTextStream(stdout) << license.readAll();
            return 0;
        }
        const bool uninstall = arg == "--uninstall" || arg == "--uninstall-user";
        if (uninstall || arg == "--install" || arg == "--install-user") {
            const auto result = uninstall ? uninstallFromCommandLine() : pulse::installForUser();
            if (!result) {
                QTextStream(stderr) << result.error() << Qt::endl;
                return 1;
            }
            QTextStream(stdout) << (uninstall ? "已卸载 PulseClick，已清除快捷键设置，保留预设。"
                                              : "已安装到 ~/.local/bin/pulseclick，可从应用菜单打开 PulseClick 或 Mini。")
                                << Qt::endl;
            return 0;
        }
        if (arg == "--check-shortcuts") {
            pulse::ShortcutPortal portal;
            QObject::connect(&portal, &pulse::ShortcutPortal::probed, &app, [&app] {
                reportPortalProbe();
                app.quit();
            });
            QObject::connect(&portal, &pulse::ShortcutPortal::problem, &app, [&app](const QString &problem) {
                QTextStream(stderr) << problem << Qt::endl;
                app.exit(1);
            });
            QTimer::singleShot(0, &portal, &pulse::ShortcutPortal::probe);
            return app.exec();
        }
        if (arg == "--check") {
            bool ok = true;
            for (bool right : {false, true}) {
                pulse::Devices devices;
                const auto result = devices.open(right);
                QTextStream(stdout) << (right ? "右键" : "左键") << "    可读鼠标 "
                    << devices.readable() << "/" << devices.detected() << "    "
                    << (result ? QStringLiteral("uinput 配置正常") : result.error()) << Qt::endl;
                ok = ok && result.has_value();
            }
            return ok ? 0 : 1;
        }
        if (arg != "--help" && arg != "-h") {
            QTextStream(stderr) << "不支持该启动参数。" << Qt::endl;
            return 2;
        }
        QTextStream(stdout) << "PulseClick " << app.applicationVersion() << '\n'
                            << "  pulseclick           打开控制窗口\n"
                            << "  pulseclick --mini    打开迷你悬浮窗\n"
                            << "  pulseclick --license 显示 MIT 许可证全文\n"
                            << "  pulseclick --install, --install-user  为当前用户安装或更新程序、菜单和图标\n"
                            << "  pulseclick --uninstall, --uninstall-user  卸载程序、菜单和图标，清除全局快捷键，保留预设\n"
                            << "  pulseclick --check-shortcuts  检查系统全局快捷键接口\n"
                            << "  pulseclick --check   检查鼠标和 uinput，不发送点击\n";
        return 0;
    }

    QApplication app(argc, argv);
    app.setApplicationDisplayName("PulseClick");
    app.setDesktopFileName(appId);
    app.setWindowIcon(QIcon(":/qt/qml/PulseClick/icons/brand.svg"));
    QQuickStyle::setStyle("Basic");

    const bool startMini = arg == "--mini";
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(appId)) {
        QDBusInterface window(appId, windowPath, windowInterface, bus);
        const QDBusReply<void> reply = window.call("Present", startMini);
        return reply.isValid() ? 0 : 1;
    }

    pulse::Controller controller;
    QQmlApplicationEngine engine;
    engine.addImportPath("qrc:/qt/qml");
    engine.setInitialProperties({{"backend", QVariant::fromValue(&controller)}, {"visible", !startMini}});
    engine.load(QUrl("qrc:/qt/qml/PulseClick/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 2;
    auto *window = qobject_cast<QWindow *>(engine.rootObjects().constFirst());
    if (!window)
        return 2;
    controller.watch(window);
    pulse::Tray tray(controller);
    if (startMini)
        controller.showMini();
    controller.hotkeys()->restore();
    WindowActivation activation(controller);
    if (bus.isConnected()) {
        bus.registerObject(windowPath, windowInterface, &activation, QDBusConnection::ExportScriptableSlots);
        bus.connect({}, "/ScreenSaver", "org.freedesktop.ScreenSaver", "ActiveChanged",
                    &activation, SLOT(pauseOnLock(bool)));
    }
    QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1",
        "org.freedesktop.login1.Manager", "PrepareForSleep", &activation, SLOT(pauseOnLock(bool)));
    QObject::connect(&app, &QGuiApplication::aboutToQuit, &controller, &pulse::Controller::stop);
    return app.exec();
}

#include "main.moc"
