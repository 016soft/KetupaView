#pragma once

// Which release package this process runs from, if it looks for updates on its
// own. The Windows installer and the release AppImages replace themselves; the
// Flatpak shows the commands that update it. The portable ZIP and native
// builds report std::nullopt and can only point the user at the download page.

#include "update_release.h"

#include <QString>

#include <optional>

namespace ketupaview::update {

struct InstalledPackage final {
    PackageKind kind = PackageKind::WindowsInstaller;
    // The AppImage file, the Windows installation directory, or the Flatpak's
    // deployment directory on the host.
    QString targetPath;
    // Windows: installed for all users (HKLM), so the installer needs
    // administrator rights. Flatpak: in the system installation. Always false
    // for an AppImage.
    bool allUsers = false;

    [[nodiscard]] bool replacesItself() const { return kind != PackageKind::LinuxFlatpak; }
};

[[nodiscard]] std::optional<InstalledPackage> detectInstalledPackage();

// The packaging scripts put this file in the AppDir of a release AppImage:
// {"schema_version": 1, "package": "linux-appimage"}. Its absence means the
// AppImage must not replace itself.
inline constexpr char AppImageMarkerRelativePath[] = "../share/ketupaview/self-update.json";

// Reads the marker relative to the directory of the real executable (usr/bin
// inside the AppDir), following symbolic links: linuxdeploy's AppRun starts
// AppRun.wrapped -> usr/bin/ketupaview, and Qt reports that link as the
// application path. Only AppImage package kinds are accepted.
[[nodiscard]] std::optional<PackageKind> readAppImageMarker(const QString &executableFilePath);

// Reads the file Flatpak puts at /.flatpak-info in every sandbox; nullopt when
// it does not describe an installed KetupaView.
[[nodiscard]] std::optional<InstalledPackage> readFlatpakInfo(const QString &infoFilePath);

// True when the installer's InstallPath names the running executable's
// directory (case-insensitive, separator-insensitive, as on Windows).
[[nodiscard]] bool sameWindowsDirectory(const QString &left, const QString &right);

} // namespace ketupaview::update
