module;

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSaveFile>
#include <QStandardPaths>

#include <expected>

module pulse.install;

namespace pulse {
namespace {

// The Portal can close a session, but has no method to forget saved bindings.
// Use the same per-application request as DMS's Global Shortcuts settings.
auto dmsSocket() -> QString
{
    const auto socket = qEnvironmentVariable("DMS_SOCKET");
    if (!socket.isEmpty() && QFileInfo::exists(socket))
        return socket;

    // A terminal started outside the shell may not inherit DMS_SOCKET.
    auto *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return {};
    const auto pid = bus->servicePid("org.gnome.Settings.GlobalShortcutsProvider");
    if (!pid.isValid())
        return {};
    const auto path = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                    + QStringLiteral("/dms-%1.sock").arg(pid.value());
    return QFileInfo::exists(path) ? path : QString{};
}

// A running shell can lack a shortcuts provider or have no in-memory
// entry for an old installation. In that case the disk entry still needs cleanup.
enum class DmsRemoval { Removed, Offline };

auto removeFromDms(const QString &path) -> std::expected<DmsRemoval, QString>
{
    const auto failure = std::unexpected(QStringLiteral(
        "DMS 未确认清除全局快捷键。请在 DMS 全局快捷键设置里移除 PulseClick 后重试。"));
    QLocalSocket socket;
    QDeadlineTimer deadline(2000);
    socket.connectToServer(path);
    if (!socket.waitForConnected(2000))
        return failure;
    const QJsonObject request{{"id", 1}, {"method", "globalshortcuts.remove"},
                              {"params", QJsonObject{{"appId", appId}}}};
    const auto data = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    if (socket.write(data) != data.size())
        return failure;
    socket.flush();
    // The server sends its capabilities before the response to our request.
    while (!deadline.hasExpired()) {
        if (!socket.canReadLine() && !socket.waitForReadyRead(int(deadline.remainingTime())))
            break;
        if (!socket.canReadLine())
            continue;
        const auto reply = QJsonDocument::fromJson(socket.readLine()).object();
        if (reply.value("id").toInt() != 1)
            continue;
        const auto error = reply.value("error").toString();
        if (error == "app has no global shortcuts" || error == "global shortcuts manager not initialized")
            return DmsRemoval::Offline;
        if (error.isEmpty() && reply.value("result").toObject().value("success").toBool())
            return DmsRemoval::Removed;
        break;
    }
    return failure;
}

} // namespace

auto clearDesktopShortcuts() -> InstallResult
{
    const auto config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QFile file(config + "/dms/global-shortcuts.json");
    if (!file.exists() && !QFileInfo(file).isSymbolicLink())
        file.setFileName(config + "/DankMaterialShell/global-shortcuts.json");
    const QFileInfo info(file);
    if (!info.exists() && !info.isSymbolicLink())
        return {};
    const auto failure = std::unexpected(QStringLiteral("无法安全清除全局快捷键，请检查 %1").arg(file.fileName()));
    if (!info.isFile() || info.isSymbolicLink() || !file.open(QIODevice::ReadOnly))
        return failure;
    const auto original = file.readAll();
    auto root = QJsonDocument::fromJson(original).object();
    if (file.error() != QFile::NoError || !root.value("apps").isArray())
        return failure;
    auto apps = root.value("apps").toArray();
    const auto count = apps.size();
    for (auto i = apps.size(); i > 0; --i) {
        if (apps.at(i - 1).toObject().value("id").toString() == appId)
            apps.removeAt(i - 1);
    }
    if (apps.size() == count)
        return {};
    if (const auto socket = dmsSocket(); !socket.isEmpty()) {
        const auto result = removeFromDms(socket);
        if (!result)
            return std::unexpected(result.error());
        if (*result == DmsRemoval::Removed)
            return {};
    }

    // Offline uninstall. Keep all other applications and unknown fields.
    root.insert("apps", apps);
    const auto data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QSaveFile output(file.fileName());
    file.close();
    if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size()
        || !file.open(QIODevice::ReadOnly) || file.readAll() != original || !output.commit())
        return failure;
    return {};
}

} // namespace pulse
