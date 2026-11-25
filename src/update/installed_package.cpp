#include "installed_package.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace ketupaview::update {
namespace {

#if defined(Q_OS_WIN)
// Written by packaging/windows/inno/ketupaview.iss under HKA: HKCU for a
// per-user installation, HKLM for all users. A portable copy has no entry
// naming its own directory.
const QString InstallationKey = QStringLiteral("Software\\KetupaView\\Installations\\Installed");

std::optional<InstalledPackage> detectWindowsInstallation()
{
    const QString executableDirectory = QCoreApplication::applicationDirPath();
    const struct {
        const char *root;
        bool allUsers;
    } scopes[] = {{"HKEY_CURRENT_USER", false}, {"HKEY_LOCAL_MACHINE", true}};
    for (const auto &scope : scopes) {
        const QSettings registry(QStringLiteral("%1\\%2").arg(QLatin1String(scope.root),
                                                              InstallationKey),
                                 QSettings::Registry64Format);
        const QString installPath = registry.value(QStringLiteral("InstallPath")).toString();
        if (!installPath.isEmpty() && sameWindowsDirectory(installPath, executableDirectory)) {
            return InstalledPackage{PackageKind::WindowsInstaller,
                                    QDir::toNativeSeparators(installPath), scope.allUsers};
        }
    }
    return std::nullopt;
}
#endif

#if defined(Q_OS_LINUX)
std::optional<InstalledPackage> detectAppImage()
{
    // Set by the AppImage runtime to the .AppImage file being run.
    const QString appImagePath = qEnvironmentVariable("APPIMAGE");
    if (appImagePath.isEmpty() || !QFileInfo(appImagePath).isFile()) {
        return std::nullopt;
    }
    const std::optional<PackageKind> kind =
        readAppImageMarker(QCoreApplication::applicationDirPath());
    if (!kind) {
        return std::nullopt;
    }
    return InstalledPackage{*kind, QFileInfo(appImagePath).absoluteFilePath(), false};
}
#endif

} // namespace

std::optional<PackageKind> readAppImageMarker(const QString &executableDirectory)
{
    QFile marker(QDir(executableDirectory).filePath(QLatin1String(AppImageMarkerRelativePath)));
    if (!marker.open(QIODevice::ReadOnly) || marker.size() > 4096) {
        return std::nullopt;
    }
    const QJsonObject object = QJsonDocument::fromJson(marker.readAll()).object();
    if (object.value(QStringLiteral("schema_version")).toInt() != 1) {
        return std::nullopt;
    }
    const std::optional<PackageKind> kind =
        packageKindFromId(object.value(QStringLiteral("package")).toString());
    if (kind == PackageKind::WindowsInstaller) {
        return std::nullopt;
    }
    return kind;
}

bool sameWindowsDirectory(const QString &left, const QString &right)
{
    const auto normalized = [](const QString &path) {
        // Explicitly, not fromNativeSeparators(): this also runs in Linux tests.
        QString cleaned = QDir::cleanPath(path.trimmed().replace(QLatin1Char('\\'), QLatin1Char('/')));
        while (cleaned.size() > 3 && cleaned.endsWith(QLatin1Char('/'))) {
            cleaned.chop(1);
        }
        return cleaned;
    };
    const QString a = normalized(left);
    return !a.isEmpty() && a.compare(normalized(right), Qt::CaseInsensitive) == 0;
}

std::optional<InstalledPackage> detectInstalledPackage()
{
#if defined(Q_OS_WIN)
    return detectWindowsInstallation();
#elif defined(Q_OS_LINUX)
    return detectAppImage();
#else
    return std::nullopt;
#endif
}

} // namespace ketupaview::update
