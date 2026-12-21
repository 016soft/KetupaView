#include "integration_manager.h"

#include "integration_catalog.h"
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
    [[maybe_unused]] const bool customConfigHome = !options.configHome.isEmpty();
    if (options.configHome.isEmpty()) {
        options.configHome = customDataHome
            ? options.dataHome + QStringLiteral("/.config-home")
            : qEnvironmentVariable("XDG_CONFIG_HOME");
        if (options.configHome.isEmpty()) {
            options.configHome = QDir::homePath() + QStringLiteral("/.config");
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
    if (options.flatpak && !customConfigHome && !customDataHome) {
        // The same for XDG_CONFIG_HOME (~/.var/app/$FLATPAK_ID/config): the
        // xdg-config/caja/scripts permission exposes the host's ~/.config.
        options.configHome = QDir::homePath() + QStringLiteral("/.config");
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

QString IntegrationManager::desktopFileId() const
{
#ifdef Q_OS_WIN
    if (!options_.forceFilesystemBackend) {
        return {};
    }
#endif
    return linuxDesktopFileId(options_);
}

QString IntegrationManager::contextMenuNotice(const QString &path) const
{
    const QFileInfo info(path);
    const IntegrationCatalog &catalog = integrationCatalog();
    // Every file that is not a ZIP, 7z or RAR archive belongs to the images
    // group, as the script classified it before the app took over the check.
    const IntegrationFeature feature = info.isDir()
        ? IntegrationFeature::FolderContextMenu
        : catalog.archiveExtensions.contains(info.suffix().toLower())
            ? IntegrationFeature::ZipAnd7zContextMenu
            : IntegrationFeature::ImageAndCbzContextMenu;
    for (const IntegrationState &state : inspect()) {
        if (state.feature == feature && state.enabled) {
            return {};
        }
    }
    switch (feature) {
    case IntegrationFeature::FolderContextMenu:
        return QCoreApplication::translate("OsIntegration",
            "Opening folders from the file manager menu is turned off.");
    case IntegrationFeature::ZipAnd7zContextMenu:
        return QCoreApplication::translate("OsIntegration",
            "Opening ZIP, 7z and RAR archives from the file manager menu is turned off.");
    default:
        return QCoreApplication::translate("OsIntegration",
            "Opening images, CBZ and CBR files from the file manager menu is turned off.");
    }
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
    case IntegrationStatus::OtherTool: return QCoreApplication::translate("OsIntegration", "Added by another tool");
    }
    return {};
}

} // namespace ketupaview::platform
