#pragma once

#include "integration_types.h"

#include <QString>
#include <QVector>

// Desktop entries that another tool made for this AppImage. Gear Lever,
// AppImageLauncher, appimaged and similar tools copy the AppImage's embedded
// desktop file into the user's applications folder under a name of their own,
// with Exec pointing at the (often moved) AppImage. They are recognised by
// what they run, not by their file names, which differ between tools and
// versions. KetupaView's own entries carry an ownership header and are
// never reported.

namespace ketupaview::platform::linux_detail {

// The program a desktop entry's Exec or TryExec value runs: the first
// argument after an optional `env` and its NAME=value assignments, with the
// Desktop Entry quoting and %% escapes removed. Empty when there is none.
QString desktopExecProgram(const QString &value);

// The user desktop entries of other tools that run this AppImage, sorted by
// path. Empty unless this is an AppImage with a known launcher.
QVector<QString> externalAppImageDesktopEntries(const IntegrationOptions &options);

} // namespace ketupaview::platform::linux_detail
