#include <ketupaview/core/logging_settings.h>

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <utility>

namespace ketupaview {
namespace {

const QString EnabledKey = QStringLiteral("logging/enabled");
const QString LevelKey = QStringLiteral("logging/level");
const QString MaxFileSizeKey = QStringLiteral("logging/maxFileSizeMiB");
const QString BackupCountKey = QStringLiteral("logging/backupCount");

constexpr std::array<std::pair<LogLevel, const char *>, 4> LevelIds{{
    {LogLevel::Debug, "debug"},
    {LogLevel::Info, "info"},
    {LogLevel::Warning, "warning"},
    {LogLevel::Error, "error"},
}};

int boundedInteger(const QSettings &settings, const QString &key, int fallback, int minimum,
                   int maximum)
{
    bool valid = false;
    const int value = settings.value(key, fallback).toInt(&valid);
    return valid && value >= minimum && value <= maximum ? value : fallback;
}

} // namespace

QString logLevelId(LogLevel level)
{
    for (const auto &[candidate, id] : LevelIds) {
        if (candidate == level) {
            return QString::fromLatin1(id);
        }
    }
    return QStringLiteral("info");
}

std::optional<LogLevel> logLevelFromId(const QString &id)
{
    const QString normalized = id.trimmed().toLower();
    for (const auto &[level, candidate] : LevelIds) {
        if (normalized == QLatin1StringView(candidate)) {
            return level;
        }
    }
    return std::nullopt;
}

LoggingSettings LoggingSettings::load(const QSettings &settings)
{
    LoggingSettings result;
    // QVariant::toBool() turns any non-"false"/"0" text into true; accept
    // only real boolean spellings and keep the default otherwise.
    const QString enabled = settings.value(EnabledKey).toString().trimmed().toLower();
    if (enabled == QStringLiteral("false") || enabled == QStringLiteral("0")) {
        result.enabled = false;
    } else if (enabled == QStringLiteral("true") || enabled == QStringLiteral("1")) {
        result.enabled = true;
    }
    result.level = logLevelFromId(settings.value(LevelKey).toString()).value_or(LogLevel::Info);
    result.maxFileSizeMiB = boundedInteger(settings, MaxFileSizeKey, DefaultLogFileSizeMiB,
                                           MinimumLogFileSizeMiB, MaximumLogFileSizeMiB);
    result.backupCount =
        boundedInteger(settings, BackupCountKey, DefaultLogBackupCount, 0, MaximumLogBackupCount);
    return result;
}

void LoggingSettings::addSettingsValues(QVariantMap &values) const
{
    values.insert(EnabledKey, enabled);
    values.insert(LevelKey, logLevelId(level));
    values.insert(MaxFileSizeKey,
                  std::clamp(maxFileSizeMiB, MinimumLogFileSizeMiB, MaximumLogFileSizeMiB));
    values.insert(BackupCountKey, std::clamp(backupCount, 0, MaximumLogBackupCount));
}

QString logFilePathForSettingsFile(const QString &settingsFilePath)
{
    const QFileInfo settingsFile(settingsFilePath);
    const QString baseName = settingsFile.completeBaseName().isEmpty()
                                 ? QStringLiteral("KetupaView")
                                 : settingsFile.completeBaseName();
    return QDir(settingsFile.absolutePath()).filePath(baseName + QStringLiteral(".log"));
}

} // namespace ketupaview
