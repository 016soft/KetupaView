#pragma once

#include <QString>
#include <QStringList>

namespace ketupaview::platform {

// Starts a separate, detached KetupaView process showing a file or archive
// member ("Open as new instance").

// Command-line arguments that reopen path (and archiveEntryPath inside it).
[[nodiscard]] QStringList newInstanceArguments(const QString &path,
                                               const QString &archiveEntryPath);

// Program to start: the running executable, or on Linux the AppImage named by
// $APPIMAGE so the new process goes through AppRun's environment setup.
[[nodiscard]] QString newInstanceExecutable();

// Returns false when the process could not be started.
[[nodiscard]] bool launchNewInstance(const QString &path, const QString &archiveEntryPath);

} // namespace ketupaview::platform
