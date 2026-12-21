#pragma once

#include "integration_types.h"

#include <QSet>
#include <QString>

// The "View with KetupaView" scripts of the file managers that show every
// script for every selection: Nautilus ($XDG_DATA_HOME/nautilus/scripts) and
// Caja ($XDG_CONFIG_HOME/caja/scripts). Neither can filter by type, so one
// script per file manager serves all three groups. It starts KetupaView with
// --context-menu, and the app explains when the selection's group is off
// (IntegrationManager::contextMenuNotice). The script file name is the menu
// label, in the system language.

namespace ketupaview::platform::linux_detail {

enum class ScriptFileManager {
    Nautilus,
    Caja,
};

QString scriptsDirectory(const IntegrationOptions &options, ScriptFileManager fileManager);

// The script to manage: ours if present, else an existing script of another
// KetupaView installation (so a handover replaces it instead of adding a
// second entry), else the system-language name.
QString contextScriptPath(const IntegrationOptions &options, ScriptFileManager fileManager);

// The enabled groups are only recorded in the script, for
// contextScriptFeatureEnabled().
QString contextScriptBody(const IntegrationOptions &options, ScriptFileManager fileManager,
                          const QSet<IntegrationFeature> &enabled);

bool contextScriptFeatureEnabled(const QString &path, IntegrationFeature feature);

} // namespace ketupaview::platform::linux_detail
