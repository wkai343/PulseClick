module;

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>

#include <expected>

module pulse.install;

namespace pulse {
namespace {

struct UserFiles {
    const QString program = QDir::home().filePath(".local/bin/pulseclick");
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString icon = data + "/icons/hicolor/scalable/apps/" + appId + ".svg";
    const QString launcher = data + "/applications/" + appId + ".desktop";

    // Keep the executable until last so a failed removal can be retried.
    auto removalOrder() const -> QStringList { return {launcher, icon, program}; }
};

// Desktop entries unescape the value once before parsing the quoted Exec argument.
auto desktopCommand(const QString &path) -> QString
{
    QString quoted = "\"";
    for (const auto ch : path) {
        if (ch == '\\' || ch == '"' || ch == '$' || ch == '`')
            quoted += '\\';
        if (ch == '%')
            quoted += '%';
        quoted += ch;
    }
    quoted += '"';
    return quoted.replace("\\", "\\\\");
}

auto fileError(const QFileDevice &file) -> std::unexpected<QString>
{
    return std::unexpected(QStringLiteral("无法安装 %1（%2）").arg(file.fileName(), file.errorString()));
}

} // namespace

auto hasUserInstallation() -> bool
{
    for (const auto &path : UserFiles{}.removalOrder()) {
        const QFileInfo info(path);
        if (info.exists() || info.isSymbolicLink())
            return true;
    }
    return false;
}

auto installForUser() -> InstallResult
{
    QFile source(QCoreApplication::applicationFilePath());
    if (!source.open(QIODevice::ReadOnly))
        return fileError(source);

    const UserFiles files;
    const auto &bin = files.program;
    if (bin.contains('\n') || bin.contains('\r') || bin.contains('='))
        return std::unexpected(QStringLiteral("主目录路径包含应用菜单不支持的字符。"));

    QFile entry(QStringLiteral(":/install/") + appId + ".desktop");
    QFile icon(":/qt/qml/PulseClick/icons/brand.svg");
    if (!entry.open(QIODevice::ReadOnly) || !icon.open(QIODevice::ReadOnly))
        return std::unexpected(QStringLiteral("缺少内置的应用菜单或图标。"));
    auto desktop = entry.readAll();
    desktop.replace("\nExec=pulseclick", "\nExec=" + desktopCommand(bin).toUtf8());
    const auto svg = icon.readAll();

    // Stage all three files before replacing an installed version. Publish the
    // launcher last so it never points at an incomplete executable.
    QSaveFile program(bin);
    QSaveFile image(files.icon);
    QSaveFile launcher(files.launcher);
    const bool copyProgram = source.fileName() != bin;
    for (auto *output : {&program, &image, &launcher}) {
        const QFileInfo path(output->fileName());
        if (path.isSymbolicLink())
            return std::unexpected(QStringLiteral("安装位置是符号链接，请先移走 %1").arg(path.filePath()));
        if (output == &program && !copyProgram)
            continue;
        if (!QDir().mkpath(path.absolutePath()))
            return std::unexpected(QStringLiteral("无法创建安装目录 %1").arg(path.absolutePath()));
        auto mode = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther;
        if (output == &program)
            mode |= QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther;
        if (!output->open(QIODevice::WriteOnly) || !output->setPermissions(mode))
            return fileError(*output);
    }

    if (image.write(svg) != svg.size())
        return fileError(image);
    if (launcher.write(desktop) != desktop.size())
        return fileError(launcher);
    if (copyProgram) {
        char buffer[128 * 1024];
        for (;;) {
            const auto count = source.read(buffer, sizeof(buffer));
            if (count < 0)
                return fileError(source);
            if (!count)
                break;
            if (program.write(buffer, count) != count)
                return fileError(program);
        }
        if (!program.commit())
            return fileError(program);
    }
    if (!image.commit())
        return fileError(image);
    if (!launcher.commit())
        return fileError(launcher);
    return {};
}

auto checkUninstallPaths() -> InstallResult
{
    // Check all destinations before deleting anything, including dangling links.
    auto paths = UserFiles{}.removalOrder();
    paths.append(QSettings().fileName());
    for (const auto &path : paths) {
        const QFileInfo info(path);
        if (info.isSymbolicLink() || (info.exists() && !info.isFile()))
            return std::unexpected(QStringLiteral("无法卸载，请先移走符号链接或特殊文件 %1").arg(path));
    }
    return {};
}

auto uninstallForUser() -> InstallResult
{
    if (auto result = checkUninstallPaths(); !result)
        return result;

    QSettings settings;
    settings.setFallbacksEnabled(false);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        return std::unexpected(QStringLiteral("无法读取快捷键设置 %1").arg(settings.fileName()));
    if (auto result = clearDesktopShortcuts(); !result)
        return result;
    if (settings.childGroups().contains("keys")) {
        // Includes the old single-button toggle and the auto-restore flag.
        settings.remove("keys");
        settings.sync();
        if (settings.status() != QSettings::NoError)
            return std::unexpected(QStringLiteral("无法清除快捷键设置 %1").arg(settings.fileName()));
    }
    for (const auto &path : UserFiles{}.removalOrder()) {
        QFile file(path);
        if (file.exists() && !file.remove())
            return std::unexpected(QStringLiteral("无法移除 %1（%2）").arg(path, file.errorString()));
    }
    return {};
}

} // namespace pulse
