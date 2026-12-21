#include "linux_integration.h"

#include "integration_catalog.h"
#include "linux_context_menu_set.h"
#include "linux_desktop_entries.h"
#include "linux_external_entries.h"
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

// The status of a context-menu row that another installation owns.
IntegrationState otherInstallationState(IntegrationFeature feature, const ContextMenuSet &set,
                                        bool canModify)
{
    const ContextMenuLauncher launcher = set.otherLauncher();
    const bool launcherGone = !launcher.flatpak && !launcher.path.isEmpty() &&
                              !QFileInfo::exists(launcher.path);
    QString name = QDir::toNativeSeparators(launcher.path);
    if (launcher.flatpak) {
        name = QCoreApplication::translate("OsIntegration", "the KetupaView Flatpak");
    } else if (launcher.path.isEmpty()) {
        name = QCoreApplication::translate("OsIntegration", "another KetupaView installation");
    }
    const QString explanation = launcherGone
        ? QCoreApplication::translate("OsIntegration",
              "This menu entry opens %1, which no longer exists. Enabling it here moves all KetupaView context-menu entries to this installation.")
              .arg(name)
        : QCoreApplication::translate("OsIntegration",
              "This menu entry opens %1. Enabling it here moves all KetupaView context-menu entries to this installation.")
              .arg(name);
    return stateFor(feature,
                    launcherGone ? IntegrationStatus::NeedsRepair
                                 : IntegrationStatus::OtherInstallation,
                    false, canModify, explanation);
}

// What inspect found about the AppImage "Open with" entry.
struct AssociationFacts final {
    bool exists = false;
    bool owned = false;
    bool launcherAvailable = false;
    bool canModify = false;
    bool staleEntries = false;
    QString externalName; // an entry another tool made, if any
    QString ownershipError;
};

IntegrationStatus associationStatus(const AssociationFacts &facts)
{
    if (facts.exists) {
        return facts.owned ? IntegrationStatus::Enabled : IntegrationStatus::Conflict;
    }
    if (facts.staleEntries) {
        return IntegrationStatus::NeedsRepair;
    }
    return facts.canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported;
}

QString associationExplanation(const AssociationFacts &facts)
{
    if (facts.exists && !facts.owned) {
        return facts.ownershipError;
    }
    if (!facts.launcherAvailable) {
        return QCoreApplication::translate("OsIntegration", "The application launcher could not be located.");
    }
    if (facts.exists && !facts.externalName.isEmpty()) {
        return QCoreApplication::translate("OsIntegration",
            "Another tool also added this AppImage to the applications menu (%1). Turn this off to keep only one entry.")
            .arg(facts.externalName);
    }
    if (facts.staleEntries) {
        return QCoreApplication::translate("OsIntegration", "A moved AppImage registration was found; enabling this entry will replace only its stale owned files.");
    }
    return QCoreApplication::translate("OsIntegration", "Registers an Open With candidate only; it never sets the default app.");
}

// A context-menu row that this installation owns, or that nobody owns yet.
IntegrationStatus contextMenuStatus(const QStringList &missingFileManagers, bool anyPresent,
                                    bool canModify)
{
    if (!missingFileManagers.isEmpty()) {
        return IntegrationStatus::NeedsRepair;
    }
    if (anyPresent) {
        return IntegrationStatus::Enabled;
    }
    return canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported;
}

QString contextMenuExplanation(const QStringList &missingFileManagers, bool flatpak)
{
    if (!missingFileManagers.isEmpty()) {
        return QCoreApplication::translate("OsIntegration",
            "Missing menu entries: %1. Turn this option off and on to repair them.")
            .arg(missingFileManagers.join(QStringLiteral(", ")));
    }
    if (flatpak) {
        return QCoreApplication::translate("OsIntegration",
            "Optional host Dolphin, Nemo, Nautilus and Caja actions; they launch the Flatpak via file forwarding. Removing this Flatpak does not automatically remove these files.");
    }
    return QCoreApplication::translate("OsIntegration",
        "Adds per-user Dolphin, Nemo, Nautilus and Caja menu actions; Nautilus and Caja list them under Scripts.");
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
            // The export folders join the session's search path only at login
            // (Flatpak's profile script), so a first Flatpak install needs one.
            QCoreApplication::translate("OsIntegration",
                "Flatpak exports the Open With entry and icons. If KetupaView is missing from the application menu or Open With right after Flatpak was installed, log out and back in once. Change the default application in desktop settings.")));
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
        const QVector<QString> externalEntries = externalAppImageDesktopEntries(options);
        const QString externalName = externalEntries.isEmpty()
            ? QString() : QFileInfo(externalEntries.front()).fileName();
        if (!exists && !externalEntries.isEmpty()) {
            // An AppImage manager already added this copy to the menu; a
            // second entry would show KetupaView twice.
            states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
                IntegrationStatus::OtherTool, true, false,
                QCoreApplication::translate("OsIntegration",
                    "Another tool already added this AppImage to the applications menu (%1), so KetupaView does not add a second entry.")
                    .arg(externalName)));
        } else {
            const AssociationFacts facts{exists, owned, launcherAvailable, canModify,
                                         !staleAppImageEntries.isEmpty(), externalName, error};
            states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
                                   associationStatus(facts), exists && owned, canModify,
                                   associationExplanation(facts)));
        }
    }

    const ContextMenuSet contextMenus = ContextMenuSet::inspect(options);
    for (IntegrationFeature feature : contextFeatures()) {
        if (options.snap) {
            states.append(stateFor(feature, IntegrationStatus::NeedsPermission, false, false,
                QCoreApplication::translate("OsIntegration",
                    "Strict Snap confinement does not grant host menu writes; personal-files access needs store approval.")));
            continue;
        }
        const bool canModify = launcherAvailable;
        // Edited or unknown files block the row; they are never replaced.
        const QString conflict = contextMenus.conflict(feature);
        if (!conflict.isEmpty()) {
            states.append(stateFor(feature, IntegrationStatus::Conflict, false, false, conflict));
            continue;
        }
        if (contextMenus.otherInstallationOwns(feature)) {
            states.append(otherInstallationState(feature, contextMenus, canModify));
            continue;
        }
        const bool any = contextMenus.anyPresent(feature);
        // Also after an upgrade from a version that wrote fewer file managers.
        const QStringList missing = contextMenus.missingFileManagers(feature);
        states.append(stateFor(feature, contextMenuStatus(missing, any, canModify), any, canModify,
                               contextMenuExplanation(missing, options.flatpak)));
    }
    return states;
}

QString linuxDesktopFileId(const IntegrationOptions &options)
{
    if (options.flatpak) {
        return QString::fromLatin1(flatpakApplicationId);
    }
    if (options.appImage && !launcherPath(options).isEmpty()) {
        const QString path = appImageDesktopPath(options);
        if (existsOwnedAndUnmodified(path, ownerIdentity(options))) {
            return QFileInfo(path).completeBaseName();
        }
        // The entry of an AppImage manager, so the compositor shows its icon.
        const QVector<QString> externalEntries = externalAppImageDesktopEntries(options);
        if (!externalEntries.isEmpty()) {
            return QFileInfo(externalEntries.front()).completeBaseName();
        }
    }
    return QStringLiteral("ketupaview");
}

QVector<IntegrationResult> applyLinuxIntegrations(const IntegrationOptions &options,
                                                   const QVector<IntegrationRequest> &requests)
{
    const IntegrationCatalog &catalog = integrationCatalog();
    QMap<IntegrationFeature, bool> desired;
    for (const IntegrationState &state : inspectLinuxIntegrations(options)) {
        desired.insert(state.feature, state.enabled);
    }
    const bool contextsChanged = std::any_of(requests.cbegin(), requests.cend(), [](const auto &request) {
        return request.feature != IntegrationFeature::ImageAndCbzAssociation;
    });
    // Read before any change. Entries of another installation that this save
    // takes over stay enabled unless this request switches them off.
    const ContextMenuSet contextMenus = ContextMenuSet::inspect(options);
    const bool handover = contextsChanged && contextMenus.hasOtherInstallation();
    if (handover) {
        for (IntegrationFeature feature : contextFeatures()) {
            if (contextMenus.otherInstallationOwns(feature)) {
                desired.insert(feature, true);
            }
        }
    }
    for (const IntegrationRequest &request : requests) {
        desired.insert(request.feature, request.enabled);
    }
    QVector<IntegrationResult> results;
    // Validate every shared XDG target before making any changes. In particular,
    // do not install a Dolphin file from one copy and then discover that a
    // common script was edited by the user.
    if (!options.snap && !launcherPath(options).isEmpty() && contextsChanged) {
        QString conflict;
        for (const IntegrationRequest &request : requests) {
            if (conflict.isEmpty() && request.feature != IntegrationFeature::ImageAndCbzAssociation) {
                conflict = contextMenus.conflict(request.feature);
            }
        }
        if (!conflict.isEmpty()) {
            for (const IntegrationRequest &request : requests) {
                results.append({request.feature, false, conflict});
            }
            return results;
        }
    }
    // Captured before any file changes: the context-menu icons are removed
    // last, after the entries that prove they are ours are already gone.
    const bool contextEntryOwned = contextMenus.thisInstallationOwnsAny();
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
    // The first context-menu request reports failures of the shared files.
    const auto reportContextFailure = [&](const QString &error) {
        contextOperationsSucceeded = false;
        const auto changed = std::find_if(requests.cbegin(), requests.cend(), [](const auto &request) {
            return request.feature != IntegrationFeature::ImageAndCbzAssociation;
        });
        if (changed != requests.cend()) {
            results.append({changed->feature, false, error});
        }
    };
    for (const IntegrationRequest &request : requests) {
        QString error;
        bool success = false;
        if (request.feature == IntegrationFeature::ImageAndCbzAssociation) {
            if (options.flatpak || options.snap || (!options.appImage && options.packageManagedDesktop)) {
                error = QCoreApplication::translate("OsIntegration", "File-handler metadata is managed by the package or sandbox policy.");
            } else if (launcherPath(options).isEmpty()) {
                error = QCoreApplication::translate("OsIntegration", "The application launcher could not be located.");
            } else if (request.enabled && !QFileInfo::exists(appImageDesktopPath(options)) &&
                       !externalAppImageDesktopEntries(options).isEmpty()) {
                error = QCoreApplication::translate("OsIntegration",
                    "Another tool already added this AppImage to the applications menu.");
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
            success = request.enabled ? contextMenus.writeGroup(request.feature, handover, &error)
                                      : contextMenus.removeGroup(request.feature, handover, &error);
        }
        if (request.feature != IntegrationFeature::ImageAndCbzAssociation && !success) {
            contextOperationsSucceeded = false;
        }
        results.append({request.feature, success, error});
    }
    // Enabled groups that this save did not ask about are completed: the
    // other installation's entries move along in a handover, so the whole set
    // opens this installation afterwards, and entries of file managers that
    // an older version did not write are added.
    if (contextsChanged && contextIconReady && !options.snap &&
        !launcherPath(options).isEmpty()) {
        for (IntegrationFeature feature : contextFeatures()) {
            const bool requested = std::any_of(requests.cbegin(), requests.cend(),
                [feature](const auto &request) { return request.feature == feature; });
            QString error;
            if (!requested && desired.value(feature) &&
                !contextMenus.completeGroup(feature, handover, &error)) {
                reportContextFailure(error);
            }
        }
    }

    if (contextsChanged && contextIconReady && !options.snap &&
        !launcherPath(options).isEmpty()) {
        QSet<IntegrationFeature> enabled;
        for (IntegrationFeature feature : contextFeatures()) {
            if (desired.value(feature)) {
                enabled.insert(feature);
            }
        }
        QString error;
        if (!contextMenus.writeScripts(enabled, handover, &error)) {
            reportContextFailure(error);
        }
    }
    if (contextsChanged && !desiredContextEnabled && contextOperationsSucceeded &&
        !options.flatpak && !options.snap) {
        QString error;
        if (!removeContextMenuIcon(options, contextEntryOwned, &error)) {
            reportContextFailure(error);
        }
    }
    return results;
}

} // namespace ketupaview::platform
