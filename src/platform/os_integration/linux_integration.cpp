#include "linux_integration.h"

#include "integration_catalog.h"
#include "linux_desktop_entries.h"
#include "linux_managed_icons.h"
#include "linux_owned_files.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QMap>
#include <algorithm>
#include <utility>

namespace ketupaview::platform {
namespace {

using namespace linux_detail;

IntegrationState stateFor(IntegrationFeature feature, IntegrationStatus status, bool enabled,
                          bool canModify, const QString &explanation)
{
    return {feature, status, enabled, canModify, explanation};
}

QVector<IntegrationFeature> contextFeatures()
{
    return {IntegrationFeature::ImageAndCbzContextMenu,
            IntegrationFeature::ZipAnd7zContextMenu,
            IntegrationFeature::FolderContextMenu};
}

} // namespace

QVector<IntegrationState> inspectLinuxIntegrations(const IntegrationOptions &options)
{
    const bool sandboxed = options.flatpak || options.snap;
    const bool launcherAvailable = !launcherPath(options).isEmpty();
    QVector<IntegrationState> states;
    if (options.flatpak) {
        // The Flatpak export owns the .desktop launcher and MIME handlers.
        // Keep user-selected default applications untouched.
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
            IntegrationStatus::PackageManaged, true, false,
            QCoreApplication::translate("OsIntegration",
                "Flatpak exports the Open With entry and icons. Change the default application in desktop settings.")));
    } else if (options.snap) {
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
            IntegrationStatus::Unsupported, false, false,
            QCoreApplication::translate("OsIntegration",
                "Snap package metadata is not shipped; this build does not claim a confined Snap handler.")));
    } else if (!options.appImage && options.packageManagedDesktop) {
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
                               IntegrationStatus::PackageManaged, true, false,
                               QCoreApplication::translate("OsIntegration", "The package owns the Open With desktop entry; KetupaView does not change the default app.")));
    } else {
        const QString path = appImageDesktopPath(options);
        const bool exists = QFileInfo::exists(path);
        QString error;
        const bool owned = exists && isOwnedAndUnmodified(path, ownerIdentity(options), &error);
        const bool canModify = launcherAvailable && !sandboxed;
        const QVector<QString> staleAppImageEntries = staleAppImageDesktopEntries(options);
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
            exists && !owned ? IntegrationStatus::Conflict :
            exists ? IntegrationStatus::Enabled :
            !staleAppImageEntries.isEmpty() ? IntegrationStatus::NeedsRepair :
            canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported,
            exists && owned, canModify,
            exists && !owned ? error : !launcherAvailable
                ? QCoreApplication::translate("OsIntegration", "The application launcher could not be located.")
                : !staleAppImageEntries.isEmpty()
                    ? QCoreApplication::translate("OsIntegration", "A moved AppImage registration was found; enabling this entry will replace only its stale owned files.")
                : QCoreApplication::translate("OsIntegration", "Registers an Open With candidate only; it never sets the default app.")));
    }

    for (IntegrationFeature feature : contextFeatures()) {
        if (options.snap) {
            states.append(stateFor(feature, IntegrationStatus::NeedsPermission, false, false,
                QCoreApplication::translate("OsIntegration",
                    "Strict Snap confinement does not grant host menu writes; personal-files access needs store approval.")));
            continue;
        }
        const QString dolphin = options.dataHome + QStringLiteral("/kio/servicemenus/") +
                                featureDesktopName(feature);
        const QString nautilus = nautilusScriptPath(options);
        const bool dolphinExists = QFileInfo::exists(dolphin);
        const bool nautilusExists = QFileInfo::exists(nautilus);
        QString error;
        const bool dolphinOwned = dolphinExists && isOwnedAndUnmodified(dolphin, ownerIdentity(options), &error);
        QString scriptError;
        const bool nautilusOwned = nautilusExists &&
                                   isOwnedAndUnmodified(nautilus, ownerIdentity(options), &scriptError);
        const bool scriptFeature = nautilusExists && nautilusOwned &&
                                   nautilusFeatureEnabled(nautilus, feature);
        const bool any = dolphinExists || scriptFeature;
        const bool conflict = (dolphinExists && !dolphinOwned) || (nautilusExists && !nautilusOwned);
        const bool partial = any && !(dolphinExists && scriptFeature);
        const bool canModify = launcherAvailable;
        const QString explanation = conflict ? (!error.isEmpty() ? error : scriptError)
            : partial ? QCoreApplication::translate("OsIntegration", "One file-manager registration is missing; use repair by toggling this option off and on.")
            : options.flatpak
                ? QCoreApplication::translate("OsIntegration",
                    "Optional host Dolphin/Nautilus actions; they launch the Flatpak via file forwarding. Removing this Flatpak does not automatically remove these files.")
                : QCoreApplication::translate("OsIntegration", "Adds per-user Dolphin and Nautilus menu actions; Nautilus actions appear under Scripts.");
        states.append(stateFor(feature, conflict ? IntegrationStatus::Conflict
            : partial ? IntegrationStatus::NeedsRepair
            : any ? IntegrationStatus::Enabled
            : canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported,
            any && !conflict, canModify && !conflict, explanation));
    }
    return states;
}

QVector<IntegrationResult> applyLinuxIntegrations(const IntegrationOptions &options,
                                                   const QVector<IntegrationRequest> &requests)
{
    const IntegrationCatalog &catalog = integrationCatalog();
    QMap<IntegrationFeature, bool> desired;
    for (const IntegrationState &state : inspectLinuxIntegrations(options)) {
        desired.insert(state.feature, state.enabled);
    }
    for (const IntegrationRequest &request : requests) {
        desired.insert(request.feature, request.enabled);
    }
    QVector<IntegrationResult> results;
    // Validate every shared XDG target before making any changes. In particular,
    // do not install a Dolphin file from one copy and then discover that the
    // common Nautilus script belongs to a different KetupaView executable.
    if (!options.snap && !launcherPath(options).isEmpty()) {
        QString conflict;
        const QString nautilusPath = nautilusScriptPath(options);
        for (const IntegrationRequest &request : requests) {
            if (request.feature == IntegrationFeature::ImageAndCbzAssociation) {
                continue;
            }
            const QString menuPath = options.dataHome + QStringLiteral("/kio/servicemenus/") +
                                     featureDesktopName(request.feature);
            if ((QFileInfo::exists(menuPath) &&
                 !isOwnedAndUnmodified(menuPath, ownerIdentity(options), &conflict)) ||
                (QFileInfo::exists(nautilusPath) &&
                 !isOwnedAndUnmodified(nautilusPath, ownerIdentity(options), &conflict))) {
                break;
            }
        }
        if (!conflict.isEmpty()) {
            for (const IntegrationRequest &request : requests) {
                results.append({request.feature, false, conflict});
            }
            return results;
        }
    }
    const bool contextsChanged = std::any_of(requests.cbegin(), requests.cend(), [](const auto &request) {
        return request.feature != IntegrationFeature::ImageAndCbzAssociation;
    });
    // Captured before any file changes: the context-menu icons are removed
    // last, after the entries that prove they are ours are already gone.
    bool contextEntryOwned = existsOwnedAndUnmodified(nautilusScriptPath(options),
                                                      ownerIdentity(options));
    for (IntegrationFeature feature : contextFeatures()) {
        contextEntryOwned = contextEntryOwned || existsOwnedAndUnmodified(
            options.dataHome + QStringLiteral("/kio/servicemenus/") + featureDesktopName(feature),
            ownerIdentity(options));
    }
    bool desiredContextEnabled = false;
    for (IntegrationFeature feature : contextFeatures()) {
        desiredContextEnabled = desiredContextEnabled || desired.value(feature);
    }
    bool contextIconReady = true;
    QString contextIconError;
    if (contextsChanged && desiredContextEnabled && !options.flatpak && !options.snap) {
        contextIconReady = ensureContextMenuIcon(options, contextEntryOwned, &contextIconError);
    }
    bool contextOperationsSucceeded = contextIconReady;
    for (const IntegrationRequest &request : requests) {
        QString error;
        bool success = false;
        if (request.feature == IntegrationFeature::ImageAndCbzAssociation) {
            if (options.flatpak || options.snap || (!options.appImage && options.packageManagedDesktop)) {
                error = QCoreApplication::translate("OsIntegration", "File-handler metadata is managed by the package or sandbox policy.");
            } else if (launcherPath(options).isEmpty()) {
                error = QCoreApplication::translate("OsIntegration", "The application launcher could not be located.");
            } else {
                success = writeAppImageAssociation(options, catalog, request.enabled, &error);
            }
        } else if (!contextIconReady) {
            error = contextIconError;
        } else if (options.snap) {
            error = QCoreApplication::translate("OsIntegration", "Host file-manager integration is not available for this sandbox package.");
        } else if (launcherPath(options).isEmpty()) {
            error = QCoreApplication::translate("OsIntegration", "The application launcher could not be located.");
        } else {
            const QString path = options.dataHome + QStringLiteral("/kio/servicemenus/") +
                                 featureDesktopName(request.feature);
            if (request.enabled) {
                success = writeOwned(path, serviceMenuBody(request.feature, options, catalog).toUtf8(),
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                    QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                    QFileDevice::ExeOther, ownerIdentity(options), &error);
            } else {
                success = removeOwned(path, ownerIdentity(options), &error);
            }
        }
        if (request.feature != IntegrationFeature::ImageAndCbzAssociation && !success) {
            contextOperationsSucceeded = false;
        }
        results.append({request.feature, success, error});
    }

    if (contextsChanged && contextIconReady && !options.snap &&
        !launcherPath(options).isEmpty()) {
        QSet<IntegrationFeature> enabled;
        for (IntegrationFeature feature : contextFeatures()) {
            if (desired.value(feature)) {
                enabled.insert(feature);
            }
        }
        const QString path = nautilusScriptPath(options);
        QString error;
        const bool success = enabled.isEmpty()
            ? removeOwned(path, ownerIdentity(options), &error)
            : writeOwned(path, nautilusScriptBody(options, catalog, enabled).toUtf8(),
                QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                QFileDevice::ExeOther, ownerIdentity(options), &error);
        if (!success) {
            contextOperationsSucceeded = false;
            const auto changed = std::find_if(requests.cbegin(), requests.cend(), [](const auto &request) {
                return request.feature != IntegrationFeature::ImageAndCbzAssociation;
            });
            if (changed != requests.cend()) {
                results.append({changed->feature, false, error});
            }
        }
    }
    if (contextsChanged && !desiredContextEnabled && contextOperationsSucceeded &&
        !options.flatpak && !options.snap) {
        QString error;
        if (!removeContextMenuIcon(options, contextEntryOwned, &error)) {
            const auto changed = std::find_if(requests.cbegin(), requests.cend(), [](const auto &request) {
                return request.feature != IntegrationFeature::ImageAndCbzAssociation;
            });
            if (changed != requests.cend()) {
                results.append({changed->feature, false, error});
            }
        }
    }
    return results;
}

} // namespace ketupaview::platform
