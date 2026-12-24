module;

#include <QHash>
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <QRegularExpression>
#include <QSettings>
#if __has_include(<QtCore/qtmochelpers.h>)
#include <QtCore/qtmochelpers.h>
#endif

#include <algorithm>
#include <expected>
#include <utility>

module pulse.hotkeys;
import pulse.portal;

namespace pulse {
namespace {

const QMap<QString, QString> defaultKeys{{"left", "F8"}, {"right", "F9"}, {"stop", "F10"}};

const QHash<QString, QString> keyNames{
    {"Space", "space"}, {"Tab", "Tab"}, {"Return", "Return"}, {"Backspace", "BackSpace"},
    {"Ins", "Insert"}, {"Del", "Delete"}, {"Home", "Home"}, {"End", "End"},
    {"PgUp", "Page_Up"}, {"PgDown", "Page_Down"}, {"Up", "Up"}, {"Down", "Down"},
    {"Left", "Left"}, {"Right", "Right"}, {"Pause", "Pause"}, {"Menu", "Menu"},
    {"Print", "Print"}, {"-", "minus"}, {"=", "equal"}, {"[", "bracketleft"},
    {"]", "bracketright"}, {";", "semicolon"}, {"'", "apostrophe"}, {"`", "grave"},
    {",", "comma"}, {".", "period"}, {"/", "slash"}, {"\\", "backslash"}
};

struct Key {
    QString text;
    QString trigger;
};

auto parse(QString text) -> std::expected<Key, QString>
{
    const auto invalid = std::unexpected(QStringLiteral("请输入有效按键，例如 F8 或 Ctrl+Shift+K。"));
    text = text.trimmed();
    text.replace(QRegularExpression("(?i)\\b(super|win|mod)\\+"), "Meta+");
    text.replace(QRegularExpression("(?i)\\bcontrol\\+"), "Ctrl+");
    const auto sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
    if (sequence.count() != 1 || sequence[0].key() == Qt::Key_unknown)
        return invalid;
    const auto k = sequence[0];
    auto mods = k.keyboardModifiers();
    const auto key = k.key();
    QString base;
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        base = "F" + QString::number(key - Qt::Key_F1 + 1);
    else if (key >= Qt::Key_A && key <= Qt::Key_Z)
        base = QChar(ushort(key)).toLower();
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        base = QChar(ushort(key));
    else
        base = keyNames.value(QKeySequence(key).toString(QKeySequence::PortableText));
    if (base.isEmpty() || mods.testFlag(Qt::GroupSwitchModifier))
        return invalid;
    if (mods.testFlag(Qt::KeypadModifier)) {
        if (key < Qt::Key_0 || key > Qt::Key_9)
            return invalid;
        base.prepend("KP_");
    }
    // Generate the entire binding from known key symbols, never from raw input.
    QString trigger;
    if (mods.testFlag(Qt::ControlModifier)) trigger += "CTRL+";
    if (mods.testFlag(Qt::AltModifier)) trigger += "ALT+";
    if (mods.testFlag(Qt::ShiftModifier)) trigger += "SHIFT+";
    if (mods.testFlag(Qt::MetaModifier)) trigger += "LOGO+";
    return Key{sequence.toString(QKeySequence::PortableText), trigger + base};
}

} // namespace

Hotkeys::Hotkeys()
{
    QSettings settings;
    if (settings.contains("keys/left") || settings.contains("keys/right")) {
        for (const auto *id : {"left", "right", "stop"})
            keys[id] = settings.value(QStringLiteral("keys/") + id).toString();
    } else if (settings.contains("keys/toggle")) {
        // Preserve the last active button from the single-button formats.
        const int selected = settings.value("currentPreset", 0).toInt();
        const bool right = settings.value(QStringLiteral("presets/%1/right").arg(selected + 1),
                                          settings.value("right", false)).toBool();
        keys[right ? "right" : "left"] = settings.value("keys/toggle").toString();
        keys["stop"] = settings.value("keys/stop").toString();
    } else {
        keys = defaultKeys;
    }
    connect(&portal, &ShortcutPortal::bound, this, [this](const QMap<QString, QString> &labels) {
        const bool initial = pending;
        if (initial)
            keys = requested;
        pending = false;
        global = true;
        failure.clear();
        assigned = labels;
        if (initial)
            save();
        emit changed();
        if (initial)
            emit applied();
    });
    connect(&portal, &ShortcutPortal::problem, this, [this](const QString &message) {
        const bool wasActive = global;
        failure = message;
        global = pending = false;
        if (wasActive)
            emit sessionLost();
        emit changed();
    });
    connect(&portal, &ShortcutPortal::configureFailed, this, [this] {
        failure = QStringLiteral("请从桌面系统设置中修改快捷键。");
        emit changed();
    });
    connect(&portal, &ShortcutPortal::activated, this, [this](const QString &id) {
        if (id == "stop")
            emit stopRequested();
        else if (!editing)
            emit toggleRequested(id == "right");
    });
}

auto Hotkeys::resetForUninstall() -> void
{
    // Invalidate pending replies as well as the active session. The uninstaller
    // removes the settings group, so never save the defaults here.
    portal.close();
    global = pending = false;
    keys = defaultKeys;
    requested.clear();
    assigned.clear();
    failure.clear();
    emit changed();
    emit applied();
}

auto Hotkeys::restore() -> void
{
    // Only restore previously applied bindings. Prefilled keys and shortcuts
    // disabled in older versions still need an explicit Apply.
    if (!QSettings().value("keys/global", false).toBool())
        return;
    if (const auto result = applyBindings(keys); !result) {
        failure = result.error();
        emit changed();
    }
}

auto Hotkeys::save() -> void
{
    QSettings settings;
    settings.setValue("keys/left", leftKey());
    settings.setValue("keys/right", rightKey());
    settings.setValue("keys/stop", stopKey());
    settings.setValue("keys/global", global);
    settings.sync();
}

auto Hotkeys::record(int key, int modifiers) const -> QString
{
    if (key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Shift ||
        key == Qt::Key_Meta || key == Qt::Key_AltGr)
        return {};
    const QKeyCombination chord(Qt::KeyboardModifiers::fromInt(modifiers), Qt::Key(key));
    const auto parsed = parse(QKeySequence(chord).toString(QKeySequence::PortableText));
    return parsed ? parsed->text : QString{};
}

auto Hotkeys::apply(const QString &left, const QString &right, const QString &stop) -> QString
{
    const auto result = applyBindings({{"left", left}, {"right", right}, {"stop", stop}});
    return result ? QString{} : result.error();
}

auto Hotkeys::applyBindings(const QMap<QString, QString> &entries)
    -> std::expected<void, QString>
{
    if (pending)
        return std::unexpected(QStringLiteral("正在等待系统确认。"));
    QMap<QString, QString> names, triggers;
    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
        if (it.value().trimmed().isEmpty())
            continue;
        const auto key = parse(it.value());
        if (!key)
            return std::unexpected(key.error());
        if (key->text == "Ctrl+M")
            return std::unexpected(QStringLiteral("Ctrl+M 用于切换 Mini，请换一个组合。"));
        if (std::ranges::contains(std::as_const(triggers), key->trigger))
            return std::unexpected(QStringLiteral("左键、右键和全部停止不能使用相同的快捷键。"));
        names[it.key()] = key->text;
        triggers[it.key()] = key->trigger;
    }
    failure.clear();
    if (triggers.isEmpty()) {
        portal.close();
        global = false;
        keys.clear();
        requested.clear();
        assigned.clear();
        save();
        emit changed();
        emit applied();
    } else if (global && names == keys) {
        emit applied();
    } else {
        requested = names;
        pending = true;
        global = false;
        emit changed();
        portal.bind(triggers);
    }
    return {};
}

auto Hotkeys::cancel() -> void
{
    if (!pending)
        return;
    portal.close();
    pending = false;
    failure = QStringLiteral("已取消授权，全局快捷键未生效。");
    emit changed();
}

} // namespace pulse

#include "hotkeys.moc"
