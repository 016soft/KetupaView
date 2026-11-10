#pragma once

#include <ketupaview/core/logging_settings.h>

#include <QString>
#include <QtGlobal>

namespace ketupaview {

// Persistent, size-rotated application log (KetupaView.log beside the
// settings file). It is a Qt message handler: every qDebug/qInfo/qWarning/
// qCritical at or above the configured level is appended to the file, then
// passed on unchanged to the handler that was installed before it (Qt's
// default prints to stderr or the debugger), so console output is kept.
//
// Each line is flushed when written, so the last lines before a hang or
// crash survive. Writing and rotation are serialized by one mutex; messages
// logged while a message is being written on the same thread (for example a
// Qt warning raised by the file I/O itself) skip the file and only go to the
// previous handler, so the handler never recurses or deadlocks. Failure to
// open or write the file never throws: it is recorded in lastError() and
// the log continues to stderr only.
//
// Install it before other filtering handlers (installCancelledDecodeLogFilter)
// so messages they drop never reach the file.
class ApplicationLog final {
public:
    struct Options final {
        QString filePath;
        bool enabled = true;
        LogLevel level = LogLevel::Info;
        // Rotates before a write would make the active file larger than this.
        qint64 maxFileBytes = qint64(DefaultLogFileSizeMiB) * 1024 * 1024;
        int backupCount = DefaultLogBackupCount;
    };

    [[nodiscard]] static Options optionsFor(const QString &filePath, const LoggingSettings &settings);

    // Installs the handler on first use; later calls only reconfigure.
    static void install(const Options &options);
    // Applies changed preferences to the installed log (same file). Changes
    // take effect with the next message; does nothing before install().
    static void configure(const LoggingSettings &settings);
    static void configure(const Options &options);
    // Restores the previous handler and closes the file (used by tests).
    static void uninstall();

    [[nodiscard]] static bool isInstalled() noexcept;
    // True when messages of this level are currently written to the file.
    [[nodiscard]] static bool writes(LogLevel level) noexcept;
    [[nodiscard]] static QString filePath();
    [[nodiscard]] static QString lastError();
};

} // namespace ketupaview
