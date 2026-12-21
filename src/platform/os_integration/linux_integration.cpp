#include "linux_integration.h"

#include "integration_catalog.h"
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

QString serviceMenuPath(const IntegrationOptions &options, IntegrationFeature feature)
{
    return options.dataHome + QStringLiteral("/kio/servicemenus/") + featureDesktopName(feature);
}

// The context-menu entries are one shared set (three Dolphin files and one
// Nautilus script with fixed names), so only one installation can own them.
// When another KetupaView installation wrote some of them, saving a
// context-menu change here hands the whole set over to this installation,
// keeping which entries are enabled. Edited files are never replaced.
struct ContextMenuSet final {
    QMap<IntegrationFeature, OwnedFileState> serviceMenus;
    QString scriptPath;
    OwnedFileState script;

    [[nodiscard]] bool otherInstallationOwns(IntegrationFeature feature) const
    {
        return serviceMenus.value(feature).ownership == FileOwnership::OtherInstallation ||
               (script.ownership == FileOwnership::OtherInstallation &&
                nautilusFeatureEnabled(scriptPath, feature));
    }
    [[nodiscard]] bool hasOtherInstallation() const
    {
        if (script.ownership == FileOwnership::OtherInstallation) {
            return true;
        }
        return std::any_of(serviceMenus.cbegin(), serviceMenus.cend(), [](const auto &menu) {
            return menu.ownership == FileOwnership::OtherInstallation;
        });
    }
    // Who the other installation is, from the first of its files.
    [[nodiscard]] ContextMenuLauncher otherLauncher() const
    {
        for (const OwnedFileState &menu : serviceMenus) {
            if (menu.ownership == FileOwnership::OtherInstallation) {
                return contextMenuLauncher(menu.body);
            }
        }
        return contextMenuLauncher(script.body);
    }
};

ContextMenuSet inspectContextMenus(const IntegrationOptions &options)
{
    ContextMenuSet set;
    const QString owner = ownerIdentity(options);
    for (IntegrationFeature feature : contextFeatures()) {
        set.serviceMenus.insert(feature, inspectOwnedFile(serviceMenuPath(options, feature), owner));
    }
    set.scriptPath = nautilusScriptPath(options);
    set.script = inspectOwnedFile(set.scriptPath, owner);
    return set;
}

// The status of a context-menu row that another installation owns.
IntegrationState otherInstallationState(IntegrationFeature feature, const ContextMenuSet &set,
                                        bool canModify)
{
    const ContextMenuLauncher launcher = set.otherLauncher();
    const bool launcherGone = !launcher.flatpak && !launcher.path.isEmpty() &&
                              !QFileInfo::exists(launcher.path);
    const QString name = launcher.flatpak
        ? QCoreApplication::translate("OsIntegration", "the KetupaView Flatpak")
        : launcher.path.isEmpty()
            ? QCoreApplication::translate("OsIntegration", "another KetupaView installation")
            : QDir::toNativeSeparators(launcher.path);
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
            const QString explanation = exists && !owned ? error : !launcherAvailable
                ? QCoreApplication::translate("OsIntegration", "The application launcher could not be located.")
                : exists && !externalEntries.isEmpty()
                    ? QCoreApplication::translate("OsIntegration",
                          "Another tool also added this AppImage to the applications menu (%1). Turn this off to keep only one entry.")
                          .arg(externalName)
                : !staleAppImageEntries.isEmpty()
                    ? QCoreApplication::translate("OsIntegration", "A moved AppImage registration was found; enabling this entry will replace only its stale owned files.")
                : QCoreApplication::translate("OsIntegration", "Registers an Open With candidate only; it never sets the default app.");
            states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
                exists && !owned ? IntegrationStatus::Conflict :
                exists ? IntegrationStatus::Enabled :
                !staleAppImageEntries.isEmpty() ? IntegrationStatus::NeedsRepair :
                canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported,
                exists && owned, canModify, explanation));
        }
    }

    const ContextMenuSet contextMenus = inspectContextMenus(options);
    for (IntegrationFeature feature : contextFeatures()) {
        if (options.snap) {
            states.append(stateFor(feature, IntegrationStatus::NeedsPermission, false, false,
                QCoreApplication::translate("OsIntegration",
                    "Strict Snap confinement does not grant host menu writes; personal-files access needs store approval.")));
            continue;
        }
        const OwnedFileState &dolphin = contextMenus.serviceMenus.value(feature);
        const OwnedFileState &script = contextMenus.script;
        const bool canModify = launcherAvailable;
        // Edited or unknown files block the row; they are never replaced.
        if (dolphin.ownership == FileOwnership::Unverified ||
            script.ownership == FileOwnership::Unverified) {
            const QString error = dolphin.ownership == FileOwnership::Unverified ? dolphin.error
                                                                                  : script.error;
            states.append(stateFor(feature, IntegrationStatus::Conflict, false, false, error));
            continue;
        }
        if (contextMenus.otherInstallationOwns(feature)) {
            states.append(otherInstallationState(feature, contextMenus, canModify));
            continue;
        }
        const bool dolphinExists = dolphin.ownership == FileOwnership::This;
        const bool scriptFeature = script.ownership == FileOwnership::This &&
                                   nautilusFeatureEnabled(contextMenus.scriptPath, feature);
        const bool any = dolphinExists || scriptFeature;
        const bool partial = any && !(dolphinExists && scriptFeature);
        const QString explanation = partial ? QCoreApplication::translate("OsIntegration", "One file-manager registration is missing; use repair by toggling this option off and on.")
            : options.flatpak
                ? QCoreApplication::translate("OsIntegration",
                    "Optional host Dolphin/Nautilus actions; they launch the Flatpak via file forwarding. Removing this Flatpak does not automatically remove these files.")
                : QCoreApplication::translate("OsIntegration", "Adds per-user Dolphin and Nautilus menu actions; Nautilus actions appear under Scripts.");
        states.append(stateFor(feature, partial ? IntegrationStatus::NeedsRepair
            : any ? IntegrationStatus::Enabled
            : canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported,
            any, canModify, explanation));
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
    const ContextMenuSet contextMenus = inspectContextMenus(options);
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
    // do not install a Dolphin file from one copy and then discover that the
    // common Nautilus script was edited by the user.
    if (!options.snap && !launcherPath(options).isEmpty() && contextsChanged) {
        QString conflict;
        if (contextMenus.script.ownership == FileOwnership::Unverified) {
            conflict = contextMenus.script.error;
        }
        for (const IntegrationRequest &request : requests) {
            const OwnedFileState menu = contextMenus.serviceMenus.value(request.feature);
            if (conflict.isEmpty() && menu.ownership == FileOwnership::Unverified) {
                conflict = menu.error;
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
    bool contextEntryOwned = contextMenus.script.ownership == FileOwnership::This;
    for (IntegrationFeature feature : contextFeatures()) {
        contextEntryOwned = contextEntryOwned ||
            contextMenus.serviceMenus.value(feature).ownership == FileOwnership::This;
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
    constexpr QFileDevice::Permissions executableFile =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
        QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
        QFileDevice::ExeOther;
    const auto writeServiceMenu = [&](IntegrationFeature feature, QString *error) {
        return writeOwned(serviceMenuPath(options, feature),
                          serviceMenuBody(feature, options, catalog).toUtf8(), executableFile,
                          ownerIdentity(options), error, handover);
    };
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
            const QString path = serviceMenuPath(options, request.feature);
            if (request.enabled) {
                success = writeServiceMenu(request.feature, &error);
            } else {
                success = removeOwned(path, ownerIdentity(options), &error, handover);
            }
        }
        if (request.feature != IntegrationFeature::ImageAndCbzAssociation && !success) {
            contextOperationsSucceeded = false;
        }
        results.append({request.feature, success, error});
    }
    // Entries of the other installation that this save did not ask about
    // move along, so the whole set opens this installation afterwards.
    if (handover && contextIconReady && !options.snap && !launcherPath(options).isEmpty()) {
        for (IntegrationFeature feature : contextFeatures()) {
            const bool requested = std::any_of(requests.cbegin(), requests.cend(),
                [feature](const auto &request) { return request.feature == feature; });
            QString error;
            if (!requested &&
                contextMenus.serviceMenus.value(feature).ownership ==
                    FileOwnership::OtherInstallation &&
                !writeServiceMenu(feature, &error)) {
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
        const QString path = contextMenus.scriptPath;
        QString error;
        const bool success = enabled.isEmpty()
            ? removeOwned(path, ownerIdentity(options), &error, handover)
            : writeOwned(path, nautilusScriptBody(options, enabled).toUtf8(),
                         executableFile, ownerIdentity(options), &error, handover);
        if (!success) {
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
