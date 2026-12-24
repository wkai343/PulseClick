module;

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QScreen>
#include <QSettings>

#ifdef PULSE_WAYLAND_CLIENT
#include <wayland-client.h>
#include <cstring>
#endif

module pulse.controller;

namespace pulse {
namespace {

auto hasLayerShell() -> bool
{
#ifdef PULSE_WAYLAND_CLIENT
    if (!QGuiApplication::platformName().startsWith("wayland"))
        return false;
    // Read the globals on a dedicated connection without dispatching the UI's
    // event queue. Never consume an inherited one-shot WAYLAND_SOCKET.
    if (qEnvironmentVariableIsSet("WAYLAND_SOCKET"))
        return false;
    auto *display = wl_display_connect(nullptr);
    if (!display)
        return false;
    bool available = false;
    static const wl_registry_listener listener{
        [](void *data, wl_registry *, uint32_t, const char *name, uint32_t) {
            if (std::strcmp(name, "zwlr_layer_shell_v1") == 0)
                *static_cast<bool *>(data) = true;
        },
        [](void *, wl_registry *, uint32_t) {}
    };
    auto *registry = wl_display_get_registry(display);
    if (registry) {
        wl_registry_add_listener(registry, &listener, &available);
        if (wl_display_roundtrip(display) < 0)
            available = false;
        wl_registry_destroy(registry);
    }
    wl_display_disconnect(display);
    return available;
#else
    return false;
#endif
}

auto limits(QWindow *window) -> QPoint
{
    const auto *screen = window->screen();
    const auto area = window->property("layered").toBool() ? screen->size() : screen->availableSize();
    const QSize room = area - window->size();
    return {qMax(0, room.width()), qMax(0, room.height())};
}

} // namespace

auto Controller::showMini() -> void
{
    if (!mainWindow || (miniWindow && miniWindow->isVisible()))
        return;
    if (!miniWindow) {
        auto *engine = qmlEngine(mainWindow);
        if (!engine)
            return;
        const auto load = [this, engine](const QString &file) -> QWindow * {
            QQmlComponent component(engine, QUrl("qrc:/qt/qml/PulseClick/" + file));
            if (!component.isReady()) {
                qWarning().noquote() << component.errorString();
                return nullptr;
            }
            auto *object = component.createWithInitialProperties({{"backend", QVariant::fromValue(this)}});
            auto *window = qobject_cast<QWindow *>(object);
            if (!window) {
                delete object;
                qWarning().noquote() << component.errorString();
                return nullptr;
            }
            // QObject ownership only. A transient window would disappear when
            // its parent is hidden and could also inherit a tiling role.
            window->QObject::setParent(engine);
            window->installEventFilter(this);
            return window;
        };
        if (hasLayerShell())
            miniWindow = load("LayerMini.qml");
        if (!miniWindow)
            miniWindow = load("Mini.qml");
        if (!miniWindow) {
            mainWindow->show();
            current()->note = QStringLiteral("无法创建悬浮窗，已保留主窗口");
            notify(*current());
            return;
        }
        connect(miniWindow, &QWindow::screenChanged, this, [this](QScreen *screen) {
            if (screen && miniWindow)
                setMiniPosition(offset);
        });
    }
    if (auto *screen = mainWindow->screen())
        miniWindow->setScreen(screen);
    setMiniPosition(settings.value("miniOffset", QPoint(16, 48)).toPoint());
    miniWindow->show();
    mainWindow->hide();
}

auto Controller::showMain() -> void
{
    if (!mainWindow)
        return;
    mainWindow->showNormal();
    if (miniWindow)
        miniWindow->hide();
    mainWindow->requestActivate();
}

auto Controller::setMiniPosition(QPoint position, bool save) -> void
{
    if (!miniWindow || !miniWindow->screen())
        return;
    const auto limit = limits(miniWindow);
    position.setX(qBound(0, position.x(), limit.x()));
    position.setY(qBound(0, position.y(), limit.y()));
    if (position != offset) {
        offset = position;
        if (save)
            saveMiniPosition();
        emit miniMarginsChanged();
    }
    if (!miniWindow->property("layered").toBool() && platform() != "Wayland") {
        const QRect bounds = miniWindow->screen()->availableGeometry();
        miniWindow->setPosition(bounds.right() + 1 - miniWindow->width() - offset.x(),
                                bounds.top() + offset.y());
    }
}

auto Controller::moveMini(QMargins origin, int dx, int dy) -> void
{
    setMiniPosition({origin.right() - dx, origin.top() + dy}, false);
}

auto Controller::saveMiniPosition() -> void
{
    settings.setValue("miniOffset", offset);
}

auto Controller::nextCorner() -> void
{
    if (!miniWindow || !miniWindow->screen())
        return;
    const QPoint room = limits(miniWindow);
    const bool right = offset.x() < room.x() / 2;
    const bool top = offset.y() < room.y() / 2;
    // Clockwise, starting at the upper right.
    setMiniPosition({top ? 16 : room.x() - 16, right ? room.y() - 48 : 48});
}

} // namespace pulse
