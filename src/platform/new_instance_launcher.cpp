#include "new_instance_launcher.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>

namespace ketupaview::platform {

QStringList newInstanceArguments(const QString &path, const QString &archiveEntryPath)
{
    QStringList arguments;
    if (!archiveEntryPath.isEmpty()) {
        arguments << QStringLiteral("--archive-entry") << archiveEntryPath;
    }
    arguments << path;
    return arguments;
}

QString newInstanceExecutable()
{
    QString executablePath = QCoreApplication::applicationFilePath();
#if defined(Q_OS_LINUX)
    // Relaunch the AppImage entry point rather than bypassing its AppRun setup.
    const QString appImagePath = qEnvironmentVariable("APPIMAGE");
    if (!appImagePath.isEmpty()) {
        executablePath = QFileInfo(appImagePath).absoluteFilePath();
    }
#endif
    return executablePath;
}

bool launchNewInstance(const QString &path, const QString &archiveEntryPath)
{
    return QProcess::startDetached(newInstanceExecutable(),
                                   newInstanceArguments(path, archiveEntryPath));
}

} // namespace ketupaview::platform
