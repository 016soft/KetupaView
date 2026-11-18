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
const QString PerformanceDiagnosticsKey = QStringLiteral("logging/performanceDiagnostics");

constexpr std::array<std::pair<LogLevel, const char *>, 4> LevelIds{{
    {LogLevel::Debug, "debug"},
    {LogLevel::Info, "info"},
    {LogLevel::Warning, "warning"},
    {LogLevel::Error, "error"},
}};

// QVariant::toBool() turns any non-"false"/"0" text into true; accept only
// real boolean spellings and keep the fallback otherwise.
bool strictBoolean(const QSettings &settings, const QString &key, bool fallback)
{
    const QString value = settings.value(key).toString().trimmed().toLower();
    if (value == QStringLiteral("false") || value == QStringLiteral("0")) {
        return false;
    }
    if (value == QStringLiteral("true") || value == QStringLiteral("1")) {
        return true;
    }
    return fallback;
}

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
    result.enabled = strictBoolean(settings, EnabledKey, result.enabled);
    result.level = logLevelFromId(settings.value(LevelKey).toString()).value_or(LogLevel::Info);
    result.maxFileSizeMiB = boundedInteger(settings, MaxFileSizeKey, DefaultLogFileSizeMiB,
                                           MinimumLogFileSizeMiB, MaximumLogFileSizeMiB);
    result.backupCount =
        boundedInteger(settings, BackupCountKey, DefaultLogBackupCount, 0, MaximumLogBackupCount);
    result.performanceDiagnostics =
        strictBoolean(settings, PerformanceDiagnosticsKey, result.performanceDiagnostics);
    return result;
}

void LoggingSettings::addSettingsValues(QVariantMap &values) const
{
    values.insert(EnabledKey, enabled);
    values.insert(LevelKey, logLevelId(level));
    values.insert(MaxFileSizeKey,
                  std::clamp(maxFileSizeMiB, MinimumLogFileSizeMiB, MaximumLogFileSizeMiB));
    values.insert(BackupCountKey, std::clamp(backupCount, 0, MaximumLogBackupCount));
    values.insert(PerformanceDiagnosticsKey, performanceDiagnostics);
}

QString logFilePathForSettingsFile(const QString &settingsFilePath)
{
    const QFileInfo settingsFile(settingsFilePath);
    const QString baseName = settingsFile.completeBaseName().isEmpty()
                                 ? QStringLiteral("KetupaView")
                                 : settingsFile.completeBaseName();
    return QDir(settingsFile.absolutePath()).filePath(baseName + QStringLiteral(".log"));
}

QString diagnosticsDirectoryForSettingsFile(const QString &settingsFilePath)
{
    return QDir(QFileInfo(settingsFilePath).absolutePath()).filePath(QStringLiteral("diagnostics"));
}

} // namespace ketupaview
