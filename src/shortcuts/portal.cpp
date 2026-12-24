module;

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QUuid>
#if __has_include(<QtCore/qtmochelpers.h>)
#include <QtCore/qtmochelpers.h>
#endif
#include <utility>

module pulse.portal;

namespace pulse {
namespace {

const QString service = "org.freedesktop.portal.Desktop";
const QString root = "/org/freedesktop/portal/desktop";
const QString api = "org.freedesktop.portal.GlobalShortcuts";
const QString requestApi = "org.freedesktop.portal.Request";
const QString sessionApi = "org.freedesktop.portal.Session";
using Entry = std::pair<QString, QVariantMap>;
using Entries = QList<Entry>;

auto token() -> QString
{
    return "pc_" + QUuid::createUuid().toString(QUuid::Id128);
}

auto method(const QString &interface, const QString &name, const QList<QVariant> &args) -> QDBusMessage
{
    auto message = QDBusMessage::createMethodCall(service, root, interface, name);
    message.setArguments(args);
    return message;
}

auto explain(const QDBusError &error) -> QString
{
    if (error.message().contains("app id", Qt::CaseInsensitive)
        || error.message().contains("app info", Qt::CaseInsensitive))
        return QStringLiteral("桌面未识别 PulseClick。请安装应用菜单入口后重试。");
    return QStringLiteral("桌面未能提供全局快捷键。请检查 GlobalShortcuts 服务。");
}
} // namespace

ShortcutPortal::ShortcutPortal()
    : connectionName(token()),
      bus(QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName))
{
    qDBusRegisterMetaType<Entry>();
    qDBusRegisterMetaType<Entries>();
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [this] {
        fail(QStringLiteral("桌面授权超时，请重试。"));
    });
    if (!bus.isConnected())
        return;
    auto *watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, &ShortcutPortal::lost);
    for (const auto *signal : {"Activated", "Deactivated", "ShortcutsChanged"})
        bus.connect(service, root, api, signal, this, SLOT(handleSignal(QDBusMessage)));
}

ShortcutPortal::~ShortcutPortal()
{
    close();
    QDBusConnection::disconnectFromBus(connectionName);
}

auto ShortcutPortal::bind(const QMap<QString, QString> &triggers) -> void
{
    close();
    specs = triggers;
    start();
}

auto ShortcutPortal::probe() -> void
{
    bind({});
}

auto ShortcutPortal::start() -> void
{
    if (!bus.isConnected()) {
        fail(QStringLiteral("没有可用的桌面会话总线。"));
        return;
    }
    phase = Step::Create;
    const auto current = generation;
    const auto create = [this, current] {
        if (current != generation)
            return;
        auto *query = new QDBusPendingCallWatcher(bus.asyncCall(method("org.freedesktop.DBus.Properties",
                 "Get", {api, "version"}), 3000), this);
        connect(query, &QDBusPendingCallWatcher::finished, this, [this, current](auto *w) {
            w->deleteLater();
            if (current != generation)
                return;
            const QDBusPendingReply<QDBusVariant> reply = *w;
            version = reply.isValid() ? reply.value().variant().toInt() : 0;
        });
        request(Step::Create, "CreateSession", {}, {{"session_handle_token", token()}});
    };

    if (registered) {
        create();
        return;
    }
    // Unsandboxed applications identify their connection before the first
    // portal call. Older portal versions may not expose the Registry.
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(method("org.freedesktop.host.portal.Registry",
        "Register", {"io.github.pulseclick.PulseClick", QVariantMap{}}), 4000), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, current, create](auto *w) {
        w->deleteLater();
        if (current != generation)
            return;
        const QDBusPendingReply<> reply = *w;
        registered = reply.isValid();
        // If the registry rejected our identity, a binding could otherwise
        // be saved under the launcher (e.g. an editor) and survive uninstall.
        if (!registered && !specs.isEmpty()
            && reply.error().type() != QDBusError::UnknownMethod
            && reply.error().type() != QDBusError::UnknownInterface) {
            fail(explain(reply.error()));
            return;
        }
        create();
    });
}

auto ShortcutPortal::watchResponse(const QString &path) -> void
{
    if (!pending.isEmpty())
        bus.disconnect(service, pending, requestApi, "Response", this,
                       SLOT(response(uint,QVariantMap,QDBusMessage)));
    pending = path;
    if (!pending.isEmpty())
        bus.connect(service, pending, requestApi, "Response", this,
                    SLOT(response(uint,QVariantMap,QDBusMessage)));
}

auto ShortcutPortal::request(Step step, const QString &name, QList<QVariant> args, QVariantMap options) -> void
{
    phase = step;
    QString sender = bus.baseService().mid(1).replace('.', '_');
    const auto id = token();
    options.insert("handle_token", id);
    args.append(options);
    const auto expected = root + "/request/" + sender + "/" + id;
    // Subscribe first. A fast compositor may send Response before the method reply.
    watchResponse(expected);
    timer.start(step == Step::Bind ? 120000 : 10000);
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(method(api, name, args), 8000), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, expected](auto *w) {
        w->deleteLater();
        if (pending != expected)
            return;
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            qWarning() << "GlobalShortcuts:" << reply.error().name() << reply.error().message();
            fail(explain(reply.error()));
        } else if (reply.value().path() != expected) {
            watchResponse(reply.value().path());
        }
    });
}

auto ShortcutPortal::response(uint code, const QVariantMap &result, const QDBusMessage &message) -> void
{
    if (pending.isEmpty() || message.path() != pending)
        return;
    resetRequest();
    if (code != 0) {
        // Response 2 means a backend error. It does not imply a conflict
        // or an explicit denial. Do not log requested keys or response data.
        const char *operation = phase == Step::Bind ? "BindShortcuts" :
                                phase == Step::List ? "ListShortcuts" : "CreateSession";
        if (code == 1) {
            fail(QStringLiteral("已取消系统授权。"));
            return;
        }
        qWarning() << "GlobalShortcuts" << operation << "failed with response" << code;
        if (phase == Step::Bind)
            fail(QStringLiteral("桌面已创建会话，但无法绑定按键（Portal 返回 %1）。").arg(code));
        else if (phase == Step::List)
            fail(QStringLiteral("桌面无法查询已有快捷键（Portal 返回 %1）。").arg(code));
        else
            fail(QStringLiteral("桌面无法创建全局快捷键会话（Portal 返回 %1）。").arg(code));
        return;
    }
    if (phase == Step::Create) {
        const auto value = result.value("session_handle");
        const auto path = value.metaType() == QMetaType::fromType<QDBusObjectPath>()
            ? value.value<QDBusObjectPath>().path() : value.toString();
        if (!path.startsWith(root + "/session/")) {
            fail(QStringLiteral("桌面返回了无效的快捷键会话。"));
            return;
        }
        session = path;
        bus.connect(service, session, sessionApi, "Closed", this, SLOT(handleSignal(QDBusMessage)));
        const auto handle = QVariant::fromValue(QDBusObjectPath(session));
        if (specs.isEmpty()) {
            request(Step::List, "ListShortcuts", {handle});
            return;
        }
        const QMap<QString, QString> descriptions{
            {"left", QStringLiteral("启停左键")}, {"right", QStringLiteral("启停右键")},
            {"stop", QStringLiteral("全部停止")}};
        Entries entries;
        for (auto it = specs.cbegin(); it != specs.cend(); ++it)
            entries.append({it.key(), {{"description", descriptions.value(it.key())},
                                       {"preferred_trigger", it.value()}}});
        request(Step::Bind, "BindShortcuts", {handle, QVariant::fromValue(entries), QString{}});
    } else if (phase == Step::List) {
        close();
        emit probed();
    } else if (phase == Step::Bind) {
        phase = Step::Live;
        update(result.value("shortcuts"));
    }
}

auto ShortcutPortal::update(const QVariant &shortcuts) -> void
{
    const auto entries = qdbus_cast<Entries>(shortcuts);
    QMap<QString, QString> labels;
    for (const auto &entry : entries) {
        if (specs.contains(entry.first)) {
            auto label = entry.second.value("trigger_description").toString();
            labels.insert(entry.first, label.isEmpty() ? QStringLiteral("系统快捷键") : label);
        }
    }
    if (labels.size() != specs.size()) {
        fail(QStringLiteral("系统未分配全部快捷键，请检查按键冲突或在系统设置中重新绑定。"));
        return;
    }
    emit bound(labels);
}

auto ShortcutPortal::handleSignal(const QDBusMessage &message) -> void
{
    if (session.isEmpty())
        return;
    if (message.member() == "Closed" && message.path() == session) {
        fail(QStringLiteral("系统已结束全局快捷键会话，请重新点击「应用」。"));
        return;
    }
    const auto args = message.arguments();
    if (phase != Step::Live || args.size() < 2 || args[0].value<QDBusObjectPath>().path() != session)
        return;
    if (message.member() == "ShortcutsChanged") {
        update(args[1]);
        return;
    }
    const auto id = args[1].toString();
    if (!specs.contains(id))
        return;
    if (message.member() == "Deactivated") {
        down.remove(id);
    } else if (message.member() == "Activated" && !down.contains(id)) {
        down.insert(id);
        emit activated(id);
    }
}

auto ShortcutPortal::configure() -> void
{
    if (!canConfigure())
        return;
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(method(api, "ConfigureShortcuts",
        {QVariant::fromValue(QDBusObjectPath(session)), QString{}, QVariantMap{}})), this);
    const auto current = generation;
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, current](auto *w) {
        w->deleteLater();
        if (current == generation && w->isError())
            emit configureFailed();
    });
}

auto ShortcutPortal::release(const QString &path, const QString &interface) -> void
{
    if (path.isEmpty() || !bus.isConnected())
        return;
    auto close = QDBusMessage::createMethodCall(service, path, interface, "Close");
    // A vanished service has already discarded our session. Don't launch
    // a new one just to close a handle owned by its predecessor.
    close.setAutoStartService(false);
    bus.call(close, QDBus::NoBlock);
}

auto ShortcutPortal::resetRequest() -> void
{
    timer.stop();
    watchResponse({});
}

auto ShortcutPortal::close() -> void
{
    ++generation;
    phase = Step::Idle;
    release(pending, requestApi);
    resetRequest();
    if (!session.isEmpty()) {
        bus.disconnect(service, session, sessionApi, "Closed", this, SLOT(handleSignal(QDBusMessage)));
        release(session, sessionApi);
        session.clear();
    }
    down.clear();
}

auto ShortcutPortal::fail(const QString &reason) -> void
{
    close();
    emit problem(reason);
}

auto ShortcutPortal::lost() -> void
{
    registered = false;
    if (phase != Step::Idle)
        fail(QStringLiteral("全局快捷键服务已断开，请重新点击「应用」。"));
}

} // namespace pulse

#include "portal.moc"
