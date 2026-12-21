#pragma once

#include "integration_catalog.h"
#include "integration_types.h"
#include "linux_context_scripts.h"
#include "linux_desktop_entries.h"
#include "linux_owned_files.h"

#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

// The files behind the three "View with KetupaView" context-menu groups, for
// four file managers: per group a Dolphin service menu and a Nemo action, and
// one Nautilus and one Caja script shared by all groups. A group counts as
// enabled when any of its entries exists, and needs repair when only some do.
//
// The files have fixed names, so only one installation can own the set. When
// another KetupaView installation wrote some of them, saving a context-menu
// change here hands the whole set over to this installation, keeping which
// entries are enabled. Edited or foreign files are never replaced.

namespace ketupaview::platform::linux_detail {

class ContextMenuSet final {
public:
    // Reads the files; it changes nothing.
    static ContextMenuSet inspect(const IntegrationOptions &options);

    // Why `feature` cannot be changed: the error of an edited or unknown file
    // among its own files or the shared scripts. Empty when it can.
    [[nodiscard]] QString conflict(IntegrationFeature feature) const;
    [[nodiscard]] bool otherInstallationOwns(IntegrationFeature feature) const;
    [[nodiscard]] bool hasOtherInstallation() const;
    // Who the other installation is, from the first of its files.
    [[nodiscard]] ContextMenuLauncher otherLauncher() const;
    [[nodiscard]] bool thisInstallationOwnsAny() const;
    // This installation's entries of `feature`, by file manager.
    [[nodiscard]] bool anyPresent(IntegrationFeature feature) const;
    // The file managers ("Dolphin", "Nemo", ...) without an entry for a
    // group that has some; empty when the group is complete or absent.
    [[nodiscard]] QStringList missingFileManagers(IntegrationFeature feature) const;

    // Writes or removes the group's Dolphin and Nemo files.
    bool writeGroup(IntegrationFeature feature, bool handover, QString *error) const;
    bool removeGroup(IntegrationFeature feature, bool handover, QString *error) const;
    // For an enabled group this save did not ask about: writes its missing
    // files (an upgrade from a version without Nemo) and, in a handover, the
    // other installation's ones; this installation's files stay as they are.
    bool completeGroup(IntegrationFeature feature, bool handover, QString *error) const;
    // Rewrites both scripts for `enabled`, or removes them when it is empty.
    bool writeScripts(const QSet<IntegrationFeature> &enabled, bool handover,
                      QString *error) const;

private:
    struct GroupFiles final {
        OwnedFileState dolphin;
        OwnedFileState nemo;
    };
    struct ScriptFile final {
        ScriptFileManager fileManager = ScriptFileManager::Nautilus;
        QString path;
        OwnedFileState state;
    };

    bool writeGroupFile(const QString &path, const QString &body, bool handover,
                        QString *error) const;

    IntegrationOptions options_;
    const IntegrationCatalog *catalog_ = nullptr;
    QMap<IntegrationFeature, GroupFiles> groups_;
    ScriptFile nautilus_;
    ScriptFile caja_;
};

} // namespace ketupaview::platform::linux_detail
