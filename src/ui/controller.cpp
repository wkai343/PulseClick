module;

#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QSettings>
#include <QTimer>
#include <QWindow>
#include <QtConcurrentRun>
#if __has_include(<QtCore/qtmochelpers.h>)
#include <QtCore/qtmochelpers.h>
#endif

module pulse.controller;
import pulse.devices;
import pulse.engine;
import pulse.hotkeys;
import pulse.install;
import pulse.worker;

namespace pulse {

ButtonChannel::ButtonChannel(Controller &controller, bool right)
    : owner(controller), isRight(right)
{
    trayDelay.setSingleShot(true);
    trayDelay.setTimerType(Qt::PreciseTimer);
    connect(&trayDelay, &QTimer::timeout, this, [this] {
        if (trayCountdown())
            owner.startWhenOutside(*this);
    });
}

auto ButtonChannel::options() const -> const Options &
{
    return owner.presets.at(owner.selected).buttons[isRight];
}

auto ButtonChannel::apply(Options next) -> void
{
    owner.presets[owner.selected].buttons[isRight] = next;
    owner.savePresets(false);
    note.clear();
    owner.clearShortcutLoss();
    emit optionsChanged();
    owner.notify(*this);
}

auto ButtonChannel::paused() const -> bool
{
    return live() && owner.miniHovered();
}

auto ButtonChannel::status() const -> QString
{
    if (!problem.isEmpty())
        return QStringLiteral("设备异常");
    if (trayCountdown())
        return QStringLiteral("即将启动");
    if (waitingForExit())
        return QStringLiteral("移出启动");
    if (stopping())
        return QStringLiteral("停止中");
    if (!live()) {
        if (owner.stoppedForShortcut())
            return QStringLiteral("热键失效");
        return total() || !note.isEmpty() ? QStringLiteral("已停止") : QStringLiteral("就绪");
    }
    if (paused())
        return QStringLiteral("已暂停");
    if (limitReached())
        return QStringLiteral("已达上限");
    if (multiply())
        return physical() < threshold() ? QStringLiteral("等待达标") : QStringLiteral("倍增中");
    return QStringLiteral("连点中");
}

Controller::Controller(QObject *parent) : QObject(parent)
{
    loadPresets();
    connect(&bindings, &Hotkeys::toggleRequested, this, &Controller::toggle);
    connect(&bindings, &Hotkeys::stopRequested, this, &Controller::stop);
    connect(&bindings, &Hotkeys::sessionLost, this, [this] {
        if (running()) {
            shortcutLost = true;
            stop();
        }
    });
    connect(&bindings, &Hotkeys::applied, this, &Controller::clearShortcutLoss);
    connect(&worker, &Worker::interrupted, this, &Controller::stop);
    connect(&worker, &Worker::ready, this, [this](bool right, int count) {
        auto &side = *button(right);
        side.mice = count;
        notify(side);
    });
    connect(&worker, &Worker::sample, this, [this](bool right, int input, int sent, qulonglong total) {
        auto &side = *button(right);
        const auto previous = side.status();
        side.stats = {input, sent, total};
        emit side.changed();
        if (previous != side.status())
            emit stateChanged();
    });
    connect(&worker, &Worker::stopped, this, [this](bool right, const QString &error,
                                                   const QString &reason, qulonglong total) {
        auto &side = *button(right);
        side.phase = ButtonChannel::Idle;
        side.problem = error;
        side.note = reason;
        side.stats = {0, 0, total};
        notify(side);
    });
    check();
}

auto Controller::notify(ButtonChannel &side) -> void
{
    emit side.changed();
    emit stateChanged();
}

auto Controller::userInstalled() const -> bool
{
    return hasUserInstallation();
}

auto Controller::install() -> void
{
    runInstallTask(installForUser);
}

auto Controller::uninstall() -> void
{
    if (auto check = checkUninstallPaths(); !check) {
        emit installationFinished(check.error());
        return;
    }
    // The portal belongs to the GUI thread. Close it before the worker
    // removes the saved shortcuts, including any unfinished authorization.
    stop();
    bindings.resetForUninstall();
    runInstallTask(uninstallForUser);
}

auto Controller::runInstallTask(InstallResult (*task)()) -> void
{
    // Keep file operations and desktop shortcut cleanup off the GUI thread.
    QtConcurrent::run(task).then(this, [this](const InstallResult &result) {
        emit installationFinished(result ? QString{} : result.error());
    });
}

auto Controller::clearShortcutLoss() -> void
{
    if (!shortcutLost)
        return;
    shortcutLost = false;
    emit leftSide.changed();
    emit rightSide.changed();
    emit stateChanged();
}

auto Controller::setRight(bool value) -> void
{
    if (value == right())
        return;
    presets[selected].right = value;
    savePresets(false);
    emit selectionChanged();
}

auto Controller::reset() -> void
{
    if (!current()->running())
        current()->apply({});
}

auto Controller::check() -> void
{
    if (running())
        return;
    shortcutLost = false;
    for (auto *side : {&leftSide, &rightSide}) {
        Devices io;
        const auto result = io.open(side->right(), &output);
        side->problem = result ? QString{} : result.error();
        side->mice = io.readable();
        side->note.clear();
        emit side->changed();
    }
    emit stateChanged();
}

auto Controller::platform() const -> QString
{
    const auto name = QGuiApplication::platformName();
    return name.startsWith("wayland") ? "Wayland" : name;
}

auto Controller::watch(QWindow *window) -> void
{
    mainWindow = window;
    window->installEventFilter(this);
}

auto Controller::setCloseToTray(bool enabled) -> void
{
    if (hideOnClose != enabled) {
        hideOnClose = enabled;
        emit stateChanged();
    }
}

auto Controller::panelsHidden() const -> bool
{
    return mainWindow && !mainWindow->isVisible() && !(miniWindow && miniWindow->isVisible());
}

auto Controller::trayUnavailable() -> void
{
    setCloseToTray(false);
    if (panelsHidden()) {
        stop();
        showMain();
    } else {
        for (auto *side : {&leftSide, &rightSide})
            if (side->trayCountdown())
                stopButton(*side);
    }
}

auto Controller::setHovered(QWindow *window) -> void
{
    const bool wasOverMini = miniHovered();
    hovered = window;
    if (wasOverMini == miniHovered() || (!leftSide.live() && !rightSide.live()))
        return;
    worker.setPaused(miniHovered());
    emit leftSide.changed();
    emit rightSide.changed();
    emit stateChanged();
}

auto Controller::eventFilter(QObject *obj, QEvent *event) -> bool
{
    auto *window = static_cast<QWindow *>(obj);
    if ((event->type() == QEvent::Enter || event->type() == QEvent::MouseButtonPress)
        && window->isVisible()) {
        setHovered(window);
    } else if (hovered == window && (event->type() == QEvent::Leave || event->type() == QEvent::Hide)) {
        setHovered(nullptr);
        for (auto *side : {&leftSide, &rightSide}) {
            if (!side->waitingForExit())
                continue;
            if (event->type() == QEvent::Leave)
                startWhenOutside(*side);
            else
                stopButton(*side);
        }
    } else if (event->type() == QEvent::KeyPress && running()) {
        // A modal popup blocks window shortcuts. Stop first and let the
        // focused control handle the same Escape key (e.g. to close Help).
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier && !key->isAutoRepeat())
            stop();
    } else if (event->type() == QEvent::Close) {
        stop();
        if (hideOnClose) {
            event->ignore();
            window->hide();
            return true;
        }
    }
    return QObject::eventFilter(obj, event);
}

auto Controller::toggle(bool right) -> void
{
    auto &side = *button(right);
    if (side.running())
        stopButton(side);
    else
        begin(side, false);
}

auto Controller::startFromTray(bool right) -> void
{
    begin(*button(right), true);
}

auto Controller::begin(ButtonChannel &side, bool fromTray) -> void
{
    if (side.running() || bindings.editing)
        return;
    settings.sync();
    side.stats = {};
    side.note.clear();
    side.problem.clear();
    clearShortcutLoss();
    if (fromTray) {
        const auto key = side.right() ? bindings.rightLabel() : bindings.leftLabel();
        if (key.isEmpty() && bindings.stopLabel().isEmpty() && mainWindow
            && (panelsHidden() || mainWindow->windowState() == Qt::WindowMinimized))
            showMini();
        side.phase = ButtonChannel::Countdown;
        side.trayDelay.start(2000);
        notify(side);
    } else {
        startWhenOutside(side);
    }
}

auto Controller::startWhenOutside(ButtonChannel &side) -> void
{
    if (hovered) {
        side.phase = ButtonChannel::Armed;
    } else if (!worker.available()) {
        side.phase = ButtonChannel::Idle;
        side.problem = QStringLiteral("无法创建停止信号");
    } else {
        side.phase = ButtonChannel::Active;
        worker.startButton(side.right(), side.options());
    }
    notify(side);
}

auto Controller::stopButton(ButtonChannel &side) -> void
{
    if (!side.running() || side.stopping())
        return;
    side.trayDelay.stop();
    if (side.live()) {
        side.phase = ButtonChannel::Stopping;
        worker.stopButton(side.right());
    } else {
        side.phase = ButtonChannel::Idle;
    }
    notify(side);
}

auto Controller::stop() -> void
{
    if (!running())
        return;
    for (auto *side : {&leftSide, &rightSide}) {
        side->trayDelay.stop();
        side->phase = side->live() || side->stopping() ? ButtonChannel::Stopping : ButtonChannel::Idle;
    }
    worker.stopAll();
    emit leftSide.changed();
    emit rightSide.changed();
    emit stateChanged();
}

} // namespace pulse

#include "controller.moc"
