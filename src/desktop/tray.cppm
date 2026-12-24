module;

#include <QMenu>
#include <QSystemTrayIcon>

#include <array>

export module pulse.tray;
import pulse.controller;

export namespace pulse {

// The menu and both Quick windows share the two channels.
class Tray final : public QObject {
public:
    explicit Tray(Controller &controller);

private:
    auto detectHost() -> void;
    auto refresh() -> void;
    auto refreshPresets() -> void;

    Controller &control;
    QMenu menu;
    QSystemTrayIcon icon{this};
    QMenu *presets;
    QAction *openMini;
    std::array<QAction *, 2> buttons;
    QAction *stop;
    QAction *hideOnClose;
    QStringList names;
    QIcon idleIcon{":/qt/qml/PulseClick/icons/brand.svg"};
    QIcon activeIcon{":/qt/qml/PulseClick/icons/active.svg"};
};
} // namespace pulse
