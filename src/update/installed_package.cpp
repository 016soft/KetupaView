#include "installed_package.h"

#include "../platform/document_portal_path.h"
#include "../platform/os_integration/linux_owned_files.h"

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
        readAppImageMarker(QCoreApplication::applicationFilePath());
    if (!kind) {
        return std::nullopt;
    }
    return InstalledPackage{*kind, QFileInfo(appImagePath).absoluteFilePath(), false};
}
#endif

} // namespace

std::optional<PackageKind> readAppImageMarker(const QString &executableFilePath)
{
    const QString executableDirectory = QFileInfo(executableFilePath).canonicalPath();
    if (executableDirectory.isEmpty()) {
        return std::nullopt;
    }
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
    if (kind != PackageKind::LinuxAppImage && kind != PackageKind::LinuxAppImageLegacy) {
        return std::nullopt;
    }
    return kind;
}

std::optional<InstalledPackage> readFlatpakInfo(const QString &infoFilePath)
{
    QFile info(infoFilePath);
    if (!info.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    // Read line by line: QSettings would split values at commas.
    QString group;
    QString name;
    QString appPath;
    for (const QString &rawLine : QString::fromUtf8(info.readAll()).split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            group = line;
        } else if (group == QStringLiteral("[Application]") && line.startsWith(QStringLiteral("name="))) {
            name = line.mid(5);
        } else if (group == QStringLiteral("[Instance]") && line.startsWith(QStringLiteral("app-path="))) {
            appPath = line.mid(9);
        }
    }
    if (name != QLatin1String(platform::linux_detail::flatpakApplicationId) || appPath.isEmpty()) {
        return std::nullopt;
    }
    return InstalledPackage{PackageKind::LinuxFlatpak, appPath,
                            appPath.startsWith(QStringLiteral("/var/lib/flatpak/"))};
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
    if (platform::runningInFlatpak()) {
        return readFlatpakInfo(QStringLiteral("/.flatpak-info"));
    }
    return detectAppImage();
#else
    return std::nullopt;
#endif
}

} // namespace ketupaview::update
