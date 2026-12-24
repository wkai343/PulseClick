module;

#include <QDBusConnection>
#include <QDBusMessage>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>

export module pulse.portal;

export namespace pulse {

// One private D-Bus connection, one XDG session. No keyboard device is opened.
class ShortcutPortal final : public QObject {
    Q_OBJECT
public:
    ShortcutPortal();
    ~ShortcutPortal() override;
    auto bind(const QMap<QString, QString> &triggers) -> void;
    auto probe() -> void;
    auto close() -> void;
    auto configure() -> void;
    auto canConfigure() const -> bool { return version >= 2 && !session.isEmpty(); }

signals:
    auto bound(QMap<QString, QString> labels) -> void;
    auto problem(QString message) -> void;
    auto activated(QString id) -> void;
    auto probed() -> void;
    auto configureFailed() -> void;

private slots:
    auto response(uint code, const QVariantMap &results, const QDBusMessage &message) -> void;
    auto handleSignal(const QDBusMessage &message) -> void;
    auto lost() -> void;

private:
    enum class Step { Idle, Create, List, Bind, Live };
    auto start() -> void;
    auto request(Step step, const QString &method, QList<QVariant> arguments, QVariantMap options = {}) -> void;
    auto watchResponse(const QString &path) -> void;
    auto fail(const QString &reason) -> void;
    auto update(const QVariant &shortcuts) -> void;
    auto release(const QString &path, const QString &interface) -> void;
    auto resetRequest() -> void;

    const QString connectionName;
    QDBusConnection bus;
    QTimer timer;
    Step phase = Step::Idle;
    QString session, pending;
    QMap<QString, QString> specs;
    QSet<QString> down;
    int version = 0;
    bool registered = false;
    unsigned generation = 0;
};

} // namespace pulse
