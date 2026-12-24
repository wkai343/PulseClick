module;

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QTest>
#include <utility>

export module pulse.test.portal;

export namespace pulse::test {
using Entries = QList<std::pair<QString, QVariantMap>>;
inline const QString api = "org.freedesktop.portal.GlobalShortcuts";
inline const QString root = "/org/freedesktop/portal/desktop";
inline const QString service = "org.freedesktop.portal.Desktop";

// Run only under dbus-run-session. All requests and signals stay on that bus.
class Desktop final : public QDBusVirtualObject {
public:
    QDBusConnection bus = QDBusConnection::sessionBus();
    QString path;
    Entries requested;
    uint code = 0;
    int closes = 0;
    bool empty = false;
    bool hasIdentity = false;
    QString registrationError;
    bool signatureOk = false;
    int configureCount = 0;

    auto introspect(const QString &) const -> QString override { return {}; }
    auto handleMessage(const QDBusMessage &m, const QDBusConnection &b) -> bool override
    {
        if (m.member() == "Register") {
            if (!registrationError.isEmpty())
                return b.send(m.createErrorReply(registrationError, "App info not found"));
            hasIdentity = m.arguments().first().toString() == "io.github.pulseclick.PulseClick";
            return b.send(m.createReply());
        }
        if (m.member() == "Get")
            return b.send(m.createReply(QVariant::fromValue(QDBusVariant(uint(2)))));
        if (m.member() == "Close") {
            ++closes;
            return !m.isReplyRequired() || b.send(m.createReply());
        }
        if (m.member() == "ConfigureShortcuts") {
            ++configureCount;
            return b.send(m.createReply());
        }
        if (m.interface() != api)
            return false;
        const auto options = qdbus_cast<QVariantMap>(m.arguments().last());
        const QString sender = m.service().mid(1).replace('.', '_');
        const QString request = root + "/request/" + sender + "/" + options.value("handle_token").toString();
        QVariantMap result;
        uint status = 0;
        if (m.member() == "CreateSession") {
            path = root + "/session/" + sender + "/" + options.value("session_handle_token").toString();
            result.insert("session_handle", path);
        } else if (m.member() == "BindShortcuts") {
            signatureOk = m.signature() == "oa(sa{sv})sa{sv}";
            requested = qdbus_cast<Entries>(m.arguments()[1]);
            auto accepted = requested;
            for (auto &entry : accepted)
                entry.second = {{"trigger_description", entry.first == "left" ? "Alt+F6" : entry.first == "right" ? "Alt+F8" : "Alt+F7"}};
            result.insert("shortcuts", QVariant::fromValue(empty ? Entries() : accepted));
            status = code;
        } else if (m.member() != "ListShortcuts") {
            return false;
        }
        auto reply = QDBusMessage::createSignal(request, "org.freedesktop.portal.Request", "Response");
        reply << status << result;
        // Alternate ordering is permitted by the portal protocol.
        if (!b.send(reply))
            return false;
        return b.send(m.createReply(QVariant::fromValue(QDBusObjectPath(request))));
    }

    auto key(const QString &name, const QString &id, QString handle = {}) -> void
    {
        auto msg = QDBusMessage::createSignal(root, api, name);
        msg << QVariant::fromValue(QDBusObjectPath(handle.isEmpty() ? path : handle))
            << id << qulonglong(123) << QVariantMap{};
        QVERIFY(bus.send(msg));
    }
};

} // namespace pulse::test
