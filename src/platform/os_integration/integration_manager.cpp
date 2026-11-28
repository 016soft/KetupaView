#include "integration_manager.h"

#include "linux_integration.h"
#include "windows_integration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <mutex>
#include <utility>

static void initializeOsIntegrationResource()
{
    Q_INIT_RESOURCE(os_integration);
}

namespace ketupaview::platform {
namespace {

IntegrationOptions detectOptions(IntegrationOptions options)
{
    const bool customDataHome = !options.dataHome.isEmpty();
    if (options.dataHome.isEmpty()) {
        options.dataHome = qEnvironmentVariable("XDG_DATA_HOME");
        if (options.dataHome.isEmpty()) {
            options.dataHome = QDir::homePath() + QStringLiteral("/.local/share");
        }
    }
    if (options.executablePath.isEmpty()) {
        options.executablePath = QCoreApplication::applicationFilePath();
    }
#ifdef Q_OS_WIN
    if (options.registryTestFile.isEmpty()) {
        options.windowsInstalled = options.windowsInstalled ||
                                  isWindowsInstalledRegistration(options.executablePath);
    }
#else
    // Tests with injected XDG roots must not inherit flatpak-builder's
    // sandbox identity when simulating AppImage/native integrations.
    if (!options.forceFilesystemBackend) {
        options.flatpak = options.flatpak ||
                          QFileInfo::exists(QStringLiteral("/.flatpak-info")) ||
                          qEnvironmentVariableIsSet("FLATPAK_ID");
        options.snap = options.snap || (qEnvironmentVariableIsSet("SNAP") &&
                                       QFileInfo(qEnvironmentVariable("SNAP")).isDir());
    }
    if (options.flatpak && !customDataHome) {
        // XDG_DATA_HOME is redirected to ~/.var/app/$FLATPAK_ID/data in a
        // Flatpak. With the narrow xdg-data/ permissions, host file-manager
        // metadata is exposed at ~/.local/share, not the private app data dir.
        options.dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    }
    if (!options.appImage) {
        const QString candidate = qEnvironmentVariable("APPIMAGE");
        const QFileInfo image(candidate);
        options.appImage = !candidate.isEmpty() && image.isFile() && image.isExecutable();
        if (options.appImage) {
            options.executablePath = image.canonicalFilePath();
        }
    }
    if (!options.packageManagedDesktop) {
        QStringList systemDataDirs = qEnvironmentVariable("XDG_DATA_DIRS").split(
            QDir::listSeparator(), Qt::SkipEmptyParts);
        if (systemDataDirs.isEmpty()) {
            systemDataDirs = {QStringLiteral("/usr/local/share"), QStringLiteral("/usr/share")};
        }
        for (const QString &directory : systemDataDirs) {
            if (QFileInfo::exists(directory + QStringLiteral("/applications/ketupaview.desktop"))) {
                options.packageManagedDesktop = true;
                break;
            }
        }
    }
#endif
    return options;
}

} // namespace

IntegrationManager::IntegrationManager(IntegrationOptions options)
    : options_(detectOptions(std::move(options)))
{
    static std::once_flag resourceInitialization;
    std::call_once(resourceInitialization, initializeOsIntegrationResource);
}

QVector<IntegrationState> IntegrationManager::inspect() const
{
#ifdef Q_OS_WIN
    if (!options_.forceFilesystemBackend) {
        return inspectWindowsIntegrations(options_);
    }
#endif
    return inspectLinuxIntegrations(options_);
}

QVector<IntegrationResult> IntegrationManager::apply(
    const QVector<IntegrationRequest> &requests) const
{
#ifdef Q_OS_WIN
    if (!options_.forceFilesystemBackend) {
        return applyWindowsIntegrations(options_, requests);
    }
#endif
    return applyLinuxIntegrations(options_, requests);
}

QString IntegrationManager::statusName(IntegrationStatus status)
{
    switch (status) {
    case IntegrationStatus::Available: return QCoreApplication::translate("OsIntegration", "Available");
    case IntegrationStatus::Enabled: return QCoreApplication::translate("OsIntegration", "Enabled");
    case IntegrationStatus::PackageManaged: return QCoreApplication::translate("OsIntegration", "Managed by package");
    case IntegrationStatus::NeedsPermission: return QCoreApplication::translate("OsIntegration", "Permission required");
    case IntegrationStatus::NeedsRepair: return QCoreApplication::translate("OsIntegration", "Repair needed");
    case IntegrationStatus::Unsupported: return QCoreApplication::translate("OsIntegration", "Unsupported");
    case IntegrationStatus::Conflict: return QCoreApplication::translate("OsIntegration", "Registration conflict");
    case IntegrationStatus::OtherInstallation: return QCoreApplication::translate("OsIntegration", "Used by another installation");
    }
    return {};
}

} // namespace ketupaview::platform
