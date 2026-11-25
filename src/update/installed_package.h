#pragma once

// Which self-updating package this process runs from, if any. Only the
// Windows installer and the release AppImages replace themselves; the
// portable ZIP, Flatpak and native builds report std::nullopt and can only
// point the user at the download page.

#include "update_release.h"

#include <QString>

#include <optional>

namespace ketupaview::update {

struct InstalledPackage final {
    PackageKind kind = PackageKind::WindowsInstaller;
    // The AppImage file, or the Windows installation directory.
    QString targetPath;
    // Windows: installed for all users (HKLM), so the installer needs
    // administrator rights. Always false on Linux.
    bool allUsers = false;
};

[[nodiscard]] std::optional<InstalledPackage> detectInstalledPackage();

// The packaging scripts put this file in the AppDir of a release AppImage:
// {"schema_version": 1, "package": "linux-appimage"}. Its absence means the
// AppImage must not replace itself.
inline constexpr char AppImageMarkerRelativePath[] = "../share/ketupaview/self-update.json";

// Reads the marker relative to the directory of the running executable
// (usr/bin inside the AppDir). Only AppImage package kinds are accepted.
[[nodiscard]] std::optional<PackageKind> readAppImageMarker(const QString &executableDirectory);

// True when the installer's InstallPath names the running executable's
// directory (case-insensitive, separator-insensitive, as on Windows).
[[nodiscard]] bool sameWindowsDirectory(const QString &left, const QString &right);

} // namespace ketupaview::update
