module;

#include <QMap>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <expected>

export module pulse.hotkeys;
import pulse.portal;

export namespace pulse {

class Hotkeys final : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HotkeySettings)
    QML_UNCREATABLE("Provided by the controller")
    Q_PROPERTY(QString leftKey READ leftKey NOTIFY changed)
    Q_PROPERTY(QString rightKey READ rightKey NOTIFY changed)
    Q_PROPERTY(QString stopKey READ stopKey NOTIFY changed)
    Q_PROPERTY(QString leftLabel READ leftLabel NOTIFY changed)
    Q_PROPERTY(QString rightLabel READ rightLabel NOTIFY changed)
    Q_PROPERTY(QString stopLabel READ stopLabel NOTIFY changed)
    Q_PROPERTY(bool globalEnabled READ globalEnabled NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool configurable READ configurable NOTIFY changed)
    Q_PROPERTY(bool editing MEMBER editing NOTIFY editingChanged)

public:
    Hotkeys();
    auto leftKey() const -> QString { return keys.value("left"); }
    auto rightKey() const -> QString { return keys.value("right"); }
    auto stopKey() const -> QString { return keys.value("stop"); }
    auto leftLabel() const -> QString { return global ? assigned.value("left") : QString{}; }
    auto rightLabel() const -> QString { return global ? assigned.value("right") : QString{}; }
    auto stopLabel() const -> QString { return global ? assigned.value("stop") : QString{}; }
    auto globalEnabled() const -> bool { return global; }
    auto configurable() const -> bool { return global && portal.canConfigure(); }
    auto busy() const -> bool { return pending; }
    auto error() const -> QString { return failure; }
    bool editing = false;
    auto restore() -> void;
    auto resetForUninstall() -> void;
    Q_INVOKABLE auto record(int key, int modifiers) const -> QString;
    Q_INVOKABLE auto apply(const QString &left, const QString &right, const QString &stop) -> QString;
    Q_INVOKABLE auto cancel() -> void;
    Q_INVOKABLE auto configure() -> void { portal.configure(); }

signals:
    auto changed() -> void;
    auto editingChanged() -> void;
    auto applied() -> void;
    auto toggleRequested(bool right) -> void;
    auto stopRequested() -> void;
    auto sessionLost() -> void;

private:
    [[nodiscard]] auto applyBindings(const QMap<QString, QString> &entries)
        -> std::expected<void, QString>;
    auto save() -> void;
    ShortcutPortal portal;
    QMap<QString, QString> keys, assigned, requested;
    QString failure;
    bool global = false;
    bool pending = false;
};

} // namespace pulse
