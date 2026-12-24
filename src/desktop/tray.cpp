module;

#include <QApplication>
#include <QDBusServiceWatcher>
#include <QMenu>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>

#include <ranges>

module pulse.tray;
import pulse.controller;
import pulse.hotkeys;

namespace pulse {

Tray::Tray(Controller &controller) : control(controller)
{
    menu.addAction(QStringLiteral("打开主窗口"), &control, &Controller::showMain);
    openMini = menu.addAction(QStringLiteral("打开 Mini"), &control, &Controller::showMini);
    presets = menu.addMenu(QStringLiteral("切换预设"));
    menu.addSeparator();
    for (bool right : {false, true}) {
        buttons[right] = menu.addAction(QString{});
        buttons[right]->setObjectName(right ? "trayRight" : "trayLeft");
        connect(buttons[right], &QAction::triggered, this, [this, right] {
            if (control.button(right)->running())
                control.toggle(right);
            else
                control.startFromTray(right);
        });
    }
    stop = menu.addAction(QStringLiteral("全部停止"), &control, &Controller::stop);
    stop->setObjectName("trayStop");
    menu.addSeparator();
    hideOnClose = menu.addAction(QStringLiteral("关闭窗口时收起到托盘"));
    hideOnClose->setCheckable(true);
    hideOnClose->setChecked(QSettings().value("tray/hideOnClose", true).toBool());
    connect(hideOnClose, &QAction::toggled, this, [this](bool enabled) {
        QSettings().setValue("tray/hideOnClose", enabled);
        control.setCloseToTray(enabled && icon.isVisible());
    });
    menu.addAction(QStringLiteral("退出 PulseClick"), this, [this] {
        control.setCloseToTray(false);
        control.stop();
        QApplication::quit();
    });

    icon.setContextMenu(&menu);
    connect(&icon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            control.showMain();
    });
    connect(&control, &Controller::stateChanged, this, &Tray::refresh);
    connect(control.hotkeys(), &Hotkeys::editingChanged, this, &Tray::refresh);
    connect(&control, &Controller::presetsChanged, this, &Tray::refreshPresets);
    refreshPresets();

    auto *watch = new QDBusServiceWatcher("org.kde.StatusNotifierWatcher",
        QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &oldOwner, const QString &newOwner) {
        if (!oldOwner.isEmpty()) {
            icon.hide();
            control.trayUnavailable();
        }
        if (!newOwner.isEmpty())
            QTimer::singleShot(250, this, &Tray::detectHost);
    });
    detectHost();
}

auto Tray::detectHost() -> void
{
    const bool available = QSystemTrayIcon::isSystemTrayAvailable();
    icon.setVisible(available);
    control.setCloseToTray(available && hideOnClose->isChecked());
}

auto Tray::refreshPresets() -> void
{
    const auto current = control.presetNames();
    if (names != current) {
        names = current;
        presets->clear();
        for (auto [i, name] : std::views::enumerate(current)) {
            auto *action = presets->addAction(QString(name).replace('&', "&&"));
            action->setCheckable(true);
            connect(action, &QAction::triggered, this, [this, index = int(i)] {
                if (!control.hotkeys()->editing)
                    control.selectPreset(index);
                refreshPresets(); // Also restore the checkmark when reselecting.
            });
        }
    }
    const auto actions = presets->actions();
    for (auto [i, action] : std::views::enumerate(actions))
        action->setChecked(i == control.presetIndex());
    refresh();
}

auto Tray::refresh() -> void
{
    const bool running = control.running();
    const bool editing = control.hotkeys()->editing;
    presets->setEnabled(!running && !editing);
    openMini->setEnabled(!editing);
    stop->setEnabled(running);
    const auto &nextIcon = running ? activeIcon : idleIcon;
    if (icon.icon().cacheKey() != nextIcon.cacheKey())
        icon.setIcon(nextIcon);
    for (bool right : {false, true}) {
        const auto *side = control.button(right);
        const auto name = right ? QStringLiteral("右键") : QStringLiteral("左键");
        auto *action = buttons[right];
        action->setEnabled(!editing && !side->stopping());
        if (side->trayCountdown() || side->waitingForExit())
            action->setText(QStringLiteral("取消%1启动 · %2").arg(name, side->status()));
        else if (side->running())
            action->setText(QStringLiteral("停止%1 · %2").arg(name, side->status()));
        else
            action->setText(QStringLiteral("启动%1（2 秒后）").arg(name));
    }

    // DMS also uses the tooltip as a single, fixed-height menu row.
    const auto left = control.leftButton()->status();
    const auto right = control.rightButton()->status();
    const auto state = left == right
        ? (running ? QStringLiteral("双键") + left : left)
        : QStringLiteral("左键%1 · 右键%2").arg(left, right);
    icon.setToolTip(QStringLiteral("PulseClick · %1 · %2")
        .arg(names.at(control.presetIndex()).simplified(), state));
}
} // namespace pulse
