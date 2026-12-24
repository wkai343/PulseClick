module;

#include <QMargins>
#include <QPointer>
#include <QSettings>
#include <QTimer>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

#include <array>
#include <expected>

export module pulse.controller;
import pulse.devices;
import pulse.engine;
import pulse.hotkeys;
import pulse.install;
import pulse.worker;

export namespace pulse {

class Controller;

class ButtonChannel final : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ButtonChannel)
    QML_UNCREATABLE("Provided by the controller")
    Q_PROPERTY(bool right READ right CONSTANT)
    Q_PROPERTY(bool multiply READ multiply WRITE setMultiply NOTIFY optionsChanged)
    Q_PROPERTY(int cps READ cps WRITE setCps NOTIFY optionsChanged)
    Q_PROPERTY(int jitter READ jitter WRITE setJitter NOTIFY optionsChanged)
    Q_PROPERTY(int threshold READ threshold WRITE setThreshold NOTIFY optionsChanged)
    Q_PROPERTY(int factor READ factor WRITE setFactor NOTIFY optionsChanged)
    Q_PROPERTY(bool limitEnabled READ limitEnabled WRITE setLimitEnabled NOTIFY optionsChanged)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY optionsChanged)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool live READ live NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)
    Q_PROPERTY(bool stopping READ stopping NOTIFY changed)
    Q_PROPERTY(bool waitingForExit READ waitingForExit NOTIFY changed)
    Q_PROPERTY(bool trayCountdown READ trayCountdown NOTIFY changed)
    Q_PROPERTY(bool limitReached READ limitReached NOTIFY changed)
    Q_PROPERTY(int physical READ physical NOTIFY changed)
    Q_PROPERTY(int generated READ generated NOTIFY changed)
    Q_PROPERTY(qulonglong total READ total NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(int mouseCount READ mouseCount NOTIFY changed)

public:
    ButtonChannel(Controller &controller, bool right);
    auto right() const -> bool { return isRight; }
    auto multiply() const -> bool { return options().multiply; }
    auto cps() const -> int { return options().cps; }
    auto jitter() const -> int { return options().jitter; }
    auto threshold() const -> int { return options().threshold; }
    auto factor() const -> int { return options().factor; }
    auto limitEnabled() const -> bool { return options().limitEnabled; }
    auto limit() const -> int { return options().limit; }
    auto setMultiply(bool value) -> void { change(&Options::multiply, value); }
    auto setCps(int value) -> void { change(&Options::cps, value); }
    auto setJitter(int value) -> void { change(&Options::jitter, value); }
    auto setThreshold(int value) -> void { change(&Options::threshold, value); }
    auto setFactor(int value) -> void { change(&Options::factor, value); }
    auto setLimitEnabled(bool value) -> void { change(&Options::limitEnabled, value); }
    auto setLimit(int value) -> void { change(&Options::limit, value); }

    auto running() const -> bool { return phase != Idle; }
    auto live() const -> bool { return phase == Active; }
    auto paused() const -> bool;
    auto stopping() const -> bool { return phase == Stopping; }
    auto waitingForExit() const -> bool { return phase == Armed; }
    auto trayCountdown() const -> bool { return phase == Countdown; }
    auto limitReached() const -> bool
    {
        return multiply() && limitEnabled() && physical() >= threshold()
            && physical() + generated() >= limit();
    }
    auto physical() const -> int { return stats.physical; }
    auto generated() const -> int { return stats.generated; }
    auto total() const -> qulonglong { return stats.total; }
    auto status() const -> QString;
    auto error() const -> QString { return problem; }
    auto message() const -> QString { return note; }
    auto mouseCount() const -> int { return mice; }

signals:
    auto optionsChanged() -> void;
    auto changed() -> void;

private:
    friend class Controller;
    template <typename T> auto change(T Options::*field, T value) -> void
    {
        if (running())
            return;
        auto next = options();
        next.*field = value;
        next.normalize();
        if (next != options())
            apply(next);
    }
    auto options() const -> const Options &;
    auto apply(Options next) -> void;

    Controller &owner;
    const bool isRight;
    enum Phase { Idle, Armed, Countdown, Active, Stopping };
    Phase phase = Idle;
    QTimer trayDelay;
    Stats stats;
    int mice = 0;
    QString problem;
    QString note;
};

class Controller final : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ClickController)
    QML_UNCREATABLE("Provided by the application")
    Q_PROPERTY(pulse::Hotkeys *hotkeys READ hotkeys CONSTANT)
    Q_PROPERTY(pulse::ButtonChannel *leftButton READ leftButton CONSTANT)
    Q_PROPERTY(pulse::ButtonChannel *rightButton READ rightButton CONSTANT)
    Q_PROPERTY(pulse::ButtonChannel *current READ current NOTIFY selectionChanged)
    Q_PROPERTY(bool right READ right WRITE setRight NOTIFY selectionChanged)
    Q_PROPERTY(QStringList presetNames READ presetNames NOTIFY presetsChanged)
    Q_PROPERTY(int presetIndex READ presetIndex NOTIFY presetsChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool closeToTray READ closeToTray NOTIFY stateChanged)
    Q_PROPERTY(bool stoppedForShortcut READ stoppedForShortcut NOTIFY stateChanged)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(QMargins miniMargins READ miniMargins NOTIFY miniMarginsChanged)

public:
    explicit Controller(QObject *parent = nullptr);
    auto hotkeys() -> Hotkeys * { return &bindings; }
    auto leftButton() -> ButtonChannel * { return &leftSide; }
    auto rightButton() -> ButtonChannel * { return &rightSide; }
    auto button(bool right) -> ButtonChannel * { return right ? &rightSide : &leftSide; }
    auto current() -> ButtonChannel * { return button(right()); }
    auto right() const -> bool { return presets.at(selected).right; }
    auto setRight(bool right) -> void;
    auto presetNames() const -> QStringList;
    auto presetIndex() const -> int { return selected; }
    Q_INVOKABLE auto presetSummary(int index) const -> QString;
    Q_INVOKABLE auto selectPreset(int index) -> void;
    Q_INVOKABLE auto copyPreset(const QString &name) -> QString;
    Q_INVOKABLE auto renamePreset(const QString &name) -> QString;
    Q_INVOKABLE auto deletePreset() -> void;

    auto running() const -> bool { return leftSide.running() || rightSide.running(); }
    auto closeToTray() const -> bool { return hideOnClose; }
    auto setCloseToTray(bool enabled) -> void;
    auto trayUnavailable() -> void;
    auto startFromTray(bool right) -> void;
    auto stoppedForShortcut() const -> bool { return shortcutLost; }
    auto platform() const -> QString;
    auto watch(QWindow *window) -> void;
    auto miniMargins() const -> QMargins { return {0, offset.y(), offset.x(), 0}; }
    Q_INVOKABLE auto showMini() -> void;
    Q_INVOKABLE auto showMain() -> void;
    Q_INVOKABLE auto moveMini(QMargins origin, int dx, int dy) -> void;
    Q_INVOKABLE auto saveMiniPosition() -> void;
    Q_INVOKABLE auto nextCorner() -> void;

    Q_INVOKABLE auto toggle(bool right) -> void;
    Q_INVOKABLE auto stop() -> void;
    Q_INVOKABLE auto reset() -> void;
    Q_INVOKABLE auto check() -> void;
    Q_INVOKABLE auto userInstalled() const -> bool;
    Q_INVOKABLE auto install() -> void;
    Q_INVOKABLE auto uninstall() -> void;

signals:
    auto installationFinished(const QString &error) -> void;
    auto selectionChanged() -> void;
    auto presetsChanged() -> void;
    auto stateChanged() -> void;
    auto miniMarginsChanged() -> void;

protected:
    auto eventFilter(QObject *obj, QEvent *event) -> bool override;

private:
    friend class ButtonChannel;
    auto runInstallTask(InstallResult (*task)()) -> void;
    auto begin(ButtonChannel &side, bool fromTray) -> void;
    auto startWhenOutside(ButtonChannel &side) -> void;
    auto stopButton(ButtonChannel &side) -> void;
    auto notify(ButtonChannel &side) -> void;
    auto clearShortcutLoss() -> void;
    auto panelsHidden() const -> bool;
    auto miniHovered() const -> bool { return miniWindow && hovered == miniWindow; }
    auto setHovered(QWindow *window) -> void;

    QSettings settings;
    Hotkeys bindings;
    struct Preset {
        QString name;
        bool right = false; // The editor tab only, never a run flag.
        std::array<Options, 2> buttons{};
    };
    QList<Preset> presets;
    int selected = 0;
    auto loadPresets() -> void;
    auto savePresets(bool all) -> void;
    auto activatePreset(int index, bool listChanged) -> void;
    [[nodiscard]] auto validatedName(const QString &name, int except = -1) const
        -> std::expected<QString, QString>;

    ButtonChannel leftSide{*this, false};
    ButtonChannel rightSide{*this, true};
    VirtualMouse output;
    Worker worker{output}; // Destroy and join the worker before releasing the mouse.
    bool shortcutLost = false;
    bool hideOnClose = false;
    auto setMiniPosition(QPoint position, bool save = true) -> void;
    QPointer<QWindow> mainWindow;
    QPointer<QWindow> miniWindow;
    QPointer<QWindow> hovered;
    QPoint offset{16, 48};
};

} // namespace pulse
