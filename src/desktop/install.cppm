module;

#include <QString>

#include <expected>

export module pulse.install;

export namespace pulse {

inline constexpr auto appId = "io.github.pulseclick.PulseClick";

auto hasUserInstallation() -> bool;

// No GUI or input devices are needed.
using InstallResult = std::expected<void, QString>;
[[nodiscard]] auto installForUser() -> InstallResult;
[[nodiscard]] auto checkUninstallPaths() -> InstallResult;
[[nodiscard]] auto uninstallForUser() -> InstallResult;

} // namespace pulse

namespace pulse {
[[nodiscard]] auto clearDesktopShortcuts() -> InstallResult;
}
