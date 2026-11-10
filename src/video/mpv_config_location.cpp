#include "mpv_config_location.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace ketupaview::ui {

QString ketupaViewMpvConfigDirectory(const QString &settingsFilePath)
{
    return QDir::cleanPath(
        QDir(QFileInfo(settingsFilePath).absolutePath()).filePath(QStringLiteral("mpv")));
}

QString standardMpvConfigDirectory()
{
#if defined(Q_OS_WIN)
    // mpv reads %APPDATA%\mpv (the roaming profile), not Qt's local AppData.
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        return QDir::cleanPath(QDir(appData).filePath(QStringLiteral("mpv")));
    }
    return QDir::home().filePath(QStringLiteral("AppData/Roaming/mpv"));
#elif defined(Q_OS_MACOS)
    return QDir::home().filePath(QStringLiteral(".config/mpv"));
#else
    // Qt resolves $XDG_CONFIG_HOME with the ~/.config fallback, as mpv does.
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("mpv"));
#endif
}

QString effectiveMpvConfigDirectory(const QString &configured, const QString &defaultDirectory)
{
    const QString trimmed = configured.trimmed();
    return QDir::cleanPath(trimmed.isEmpty() ? defaultDirectory
                                             : QFileInfo(trimmed).absoluteFilePath());
}

} // namespace ketupaview::ui
