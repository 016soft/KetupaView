#pragma once

// Applies a downloaded, checksum-verified package.
//
// Windows: the Inno Setup installer runs silently. With /KETUPAVIEWUPDATE it
// waits until this process has exited (the self-update mutex, see
// platform/installer_app_mutex.h), and when it ends, successful or not, it
// starts /KETUPAVIEWRELAUNCH=<exe> again; the next start reports the result
// (UpdateSettings::PendingUpdate).
//
// Linux AppImage: the new file is downloaded beside the running one, must
// start and report the expected version, and then replaces the old file with
// one atomic rename. Until that rename the old AppImage is untouched.

#include "installed_package.h"
#include "update_release.h"

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <functional>

class QObject;

namespace ketupaview::update {

// Where the package is downloaded to. On Linux it is a hidden file in the
// AppImage's own folder, so the final rename cannot cross file systems.
[[nodiscard]] QString stagingPath(const InstalledPackage &package, const Version &version);
// Whether the package can be staged and applied (folder and file writable).
[[nodiscard]] bool canApplyUpdate(const InstalledPackage &package, QString *error);

// silent: no questions, only a progress window (a normal update). Otherwise
// the usual setup wizard (a retry after a failed update).
[[nodiscard]] QStringList windowsInstallerArguments(const InstalledPackage &package, bool silent,
                                                    const QString &relaunchExecutable,
                                                    const QString &logPath);
// Starts the installer detached. The caller must exit right afterwards.
[[nodiscard]] bool startWindowsInstaller(const QString &installerPath,
                                         const QStringList &arguments, QString *error);

// Runs the staged AppImage with --version and, if it reports the expected
// version, renames it over target. done receives an empty string on success.
// The staged file is removed on failure.
void verifyAndReplaceAppImage(const QString &stagedPath, const QString &targetPath,
                              const Version &expectedVersion, QObject *context,
                              std::function<void(QString error)> done);
// True when the --version output names exactly this version.
[[nodiscard]] bool versionOutputMatches(const QByteArray &output, const Version &expected);

// The environment for starting another AppImage from inside this one:
// variables that point into this AppImage's mount (APPDIR and what its
// AppRun derived from it) are dropped, so the new AppImage sets up its own.
[[nodiscard]] QProcessEnvironment appImageChildEnvironment(const QProcessEnvironment &current);
[[nodiscard]] bool startAppImage(const QString &appImagePath);

} // namespace ketupaview::update
