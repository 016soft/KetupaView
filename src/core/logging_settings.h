#pragma once

#include <QSettings>
#include <QString>
#include <QVariantMap>

#include <optional>

namespace ketupaview {

// Lowest severity written to KetupaView.log. Qt's debug/info/warning/
// critical+fatal messages map onto these in order.
enum class LogLevel : int {
    Debug = 0,
    Info,
    Warning,
    Error,
};

inline constexpr int DefaultLogFileSizeMiB = 4;
inline constexpr int MinimumLogFileSizeMiB = 1;
inline constexpr int MaximumLogFileSizeMiB = 64;
inline constexpr int DefaultLogBackupCount = 3;
inline constexpr int MaximumLogBackupCount = 20;

// The [logging] group of KetupaView.ini. Invalid or out-of-range values fall
// back to the defaults instead of failing startup.
struct LoggingSettings final {
    bool enabled = true;
    LogLevel level = LogLevel::Info;
    int maxFileSizeMiB = DefaultLogFileSizeMiB;
    // Rotated files kept besides the active log (KetupaView.log.1 ... .N).
    int backupCount = DefaultLogBackupCount;
    // Measure navigation performance in memory and write a report to the
    // diagnostics folder when the app closes. Off unless the user opts in.
    bool performanceDiagnostics = false;

    [[nodiscard]] static LoggingSettings load(const QSettings &settings);
    // Adds the persisted keys ("logging/...") with their stored values.
    void addSettingsValues(QVariantMap &values) const;

    friend bool operator==(const LoggingSettings &, const LoggingSettings &) = default;
};

// The INI spelling of a level ("debug", "info", "warning", "error").
[[nodiscard]] QString logLevelId(LogLevel level);
[[nodiscard]] std::optional<LogLevel> logLevelFromId(const QString &id);

// KetupaView.log beside the given settings file (its directory and base name).
[[nodiscard]] QString logFilePathForSettingsFile(const QString &settingsFilePath);
// The "diagnostics" folder beside the given settings file, for performance
// reports.
[[nodiscard]] QString diagnosticsDirectoryForSettingsFile(const QString &settingsFilePath);

} // namespace ketupaview
