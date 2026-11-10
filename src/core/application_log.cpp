#include <ketupaview/core/application_log.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QThread>
#include <QtLogging>

#include <algorithm>
#include <atomic>
#include <mutex>

namespace ketupaview {
namespace {

// Opening the file is retried at most this often after a failure, so an
// unwritable location does not cost a directory check for every message.
constexpr qint64 ReopenRetryMilliseconds = 5000;

struct LogState final {
    std::mutex mutex;
    ApplicationLog::Options options; // guarded by mutex
    QFile file;                      // guarded by mutex
    QString lastError;               // guarded by mutex
    QElapsedTimer sinceOpenFailure;  // guarded by mutex; valid after a failure
    // When renaming fails (another process holds the file open on Windows),
    // rotation is retried only after the file grew by a further quarter.
    qint64 rotationRetrySize = 0; // guarded by mutex
    std::atomic<QtMessageHandler> previous{nullptr};
    std::atomic<bool> installed{false};
    std::atomic<bool> enabled{false};
    std::atomic<int> level{static_cast<int>(LogLevel::Info)};
};

LogState &state()
{
    // Never destroyed: Qt may still log while static objects are torn down.
    static auto *instance = new LogState;
    return *instance;
}

// Nesting of the handler on this thread. A message logged while one is being
// handled (by Qt's file I/O, or by a previous handler that logs) is not
// written to the file; one more level is still forwarded so it is not lost,
// deeper ones are dropped so a logging previous handler cannot recurse forever.
thread_local int handlerDepth = 0;

LogLevel levelFor(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return LogLevel::Debug;
    case QtInfoMsg: return LogLevel::Info;
    case QtWarningMsg: return LogLevel::Warning;
    case QtCriticalMsg:
    case QtFatalMsg: return LogLevel::Error;
    }
    return LogLevel::Error;
}

const char *typeName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return "debug";
    case QtInfoMsg: return "info";
    case QtWarningMsg: return "warning";
    case QtCriticalMsg: return "critical";
    case QtFatalMsg: return "fatal";
    }
    return "unknown";
}

QByteArray formatLine(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const char *category =
        context.category != nullptr && context.category[0] != '\0' ? context.category : "default";
    QString text = message;
    // Continuation lines stay recognizable as part of the same message.
    text.replace(QLatin1Char('\n'), QStringLiteral("\n    "));
    const auto thread = reinterpret_cast<quintptr>(QThread::currentThreadId());
#if defined(Q_OS_WIN)
    // The Windows thread id, as debuggers and dumps show it.
    const QString threadText = QString::number(thread);
#else
    const QString threadText = QStringLiteral("0x") + QString::number(thread, 16);
#endif
    return QStringLiteral("%1 %2 [%3:%4] %5: %6\n")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
             QString::fromLatin1(typeName(type)),
             QString::number(QCoreApplication::applicationPid()), threadText,
             QString::fromLatin1(category), text)
        .toUtf8();
}

QString backupName(const QString &base, int index)
{
    return base + QLatin1Char('.') + QString::number(index);
}

// Deletes KetupaView.log.N for every N above the retained count.
void removeExcessBackups(const QString &base, int backupCount)
{
    const QFileInfo active(base);
    const QDir directory = active.absoluteDir();
    const QString prefix = active.fileName() + QLatin1Char('.');
    for (const QString &name : directory.entryList({prefix + QLatin1Char('*')}, QDir::Files)) {
        bool numeric = false;
        const int index = name.mid(prefix.size()).toInt(&numeric);
        if (numeric && index > backupCount) {
            QFile::remove(directory.filePath(name));
        }
    }
}

bool openLocked(LogState &s)
{
    if (s.file.isOpen()) {
        return true;
    }
    if (s.sinceOpenFailure.isValid() && !s.sinceOpenFailure.hasExpired(ReopenRetryMilliseconds)) {
        return false;
    }
    const QString &path = s.options.filePath;
    if (path.isEmpty()) {
        s.lastError = QStringLiteral("no log file path");
        s.sinceOpenFailure.start();
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        s.lastError = QStringLiteral("cannot create the log folder");
        s.sinceOpenFailure.start();
        return false;
    }
    s.file.setFileName(path);
    if (!s.file.open(QIODevice::WriteOnly | QIODevice::Append)) {
        s.lastError = s.file.errorString();
        s.sinceOpenFailure.start();
        return false;
    }
    s.sinceOpenFailure.invalidate();
    s.lastError.clear();
    return true;
}

void rotateLocked(LogState &s)
{
    const qint64 sizeBefore = s.file.size();
    s.file.close();
    const QString &base = s.options.filePath;
    const int count = s.options.backupCount;
    bool rotated = true;
    if (count == 0) {
        rotated = QFile::remove(base);
    } else {
        QFile::remove(backupName(base, count));
        for (int index = count - 1; index >= 1; --index) {
            const QString from = backupName(base, index);
            if (QFile::exists(from)) {
                QFile::remove(backupName(base, index + 1));
                rotated = QFile::rename(from, backupName(base, index + 1)) && rotated;
            }
        }
        rotated = QFile::rename(base, backupName(base, 1)) && rotated;
    }
    removeExcessBackups(base, count);
    s.rotationRetrySize =
        rotated ? 0 : sizeBefore + std::max<qint64>(s.options.maxFileBytes / 4, 1);
    (void)openLocked(s);
}

void writeLocked(LogState &s, const QByteArray &line)
{
    if (!s.options.enabled || !openLocked(s)) {
        return;
    }
    const qint64 limit = s.options.maxFileBytes;
    if (limit > 0) {
        const qint64 size = s.file.size();
        if (size > 0 && size + line.size() > limit && size >= s.rotationRetrySize) {
            rotateLocked(s);
            if (!s.file.isOpen()) {
                return;
            }
        }
    }
    if (s.file.write(line) != line.size() || !s.file.flush()) {
        s.lastError = s.file.errorString();
        s.file.close();
        s.sinceOpenFailure.start();
    }
}

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    LogState &s = state();
    struct DepthGuard {
        DepthGuard() { ++handlerDepth; }
        ~DepthGuard() { --handlerDepth; }
    } depth;
    if (handlerDepth == 1 && s.enabled.load(std::memory_order_relaxed) &&
        static_cast<int>(levelFor(type)) >= s.level.load(std::memory_order_relaxed)) {
        try {
            const QByteArray line = formatLine(type, context, message);
            const std::lock_guard lock(s.mutex);
            writeLocked(s, line);
        } catch (...) {
            // Logging must never take the application down (e.g. bad_alloc).
        }
    }
    const QtMessageHandler previous = s.previous.load();
    if (previous != nullptr && handlerDepth <= 2) {
        previous(type, context, message);
    }
}

void applyCategoryRules(LogLevel level)
{
    // Only KetupaView's own categories are switched; Qt's internal debug
    // output stays as configured by QT_LOGGING_RULES.
    QLoggingCategory::setFilterRules(level == LogLevel::Debug
                                         ? QStringLiteral("ketupaview.*.debug=true")
                                         : QString());
}

} // namespace

ApplicationLog::Options ApplicationLog::optionsFor(const QString &filePath,
                                                   const LoggingSettings &settings)
{
    Options options;
    options.filePath = filePath;
    options.enabled = settings.enabled;
    options.level = settings.level;
    options.maxFileBytes =
        qint64(std::clamp(settings.maxFileSizeMiB, MinimumLogFileSizeMiB, MaximumLogFileSizeMiB)) *
        1024 * 1024;
    options.backupCount = std::clamp(settings.backupCount, 0, MaximumLogBackupCount);
    return options;
}

void ApplicationLog::install(const Options &options)
{
    LogState &s = state();
    configure(options);
    if (!s.installed.exchange(true)) {
        // Qt returns its default handler when no custom one was installed.
        s.previous.store(qInstallMessageHandler(messageHandler));
    }
}

void ApplicationLog::configure(const LoggingSettings &settings)
{
    LogState &s = state();
    if (!s.installed.load()) {
        return;
    }
    QString path;
    {
        const std::lock_guard lock(s.mutex);
        path = s.options.filePath;
    }
    configure(optionsFor(path, settings));
}

void ApplicationLog::configure(const Options &options)
{
    LogState &s = state();
    {
        const std::lock_guard lock(s.mutex);
        const bool pathChanged = s.options.filePath != options.filePath;
        if (pathChanged || !options.enabled) {
            s.file.close();
        }
        if (pathChanged) {
            s.sinceOpenFailure.invalidate();
            s.rotationRetrySize = 0;
        }
        s.options = options;
        s.options.backupCount = std::clamp(options.backupCount, 0, MaximumLogBackupCount);
        if (s.options.enabled && !s.options.filePath.isEmpty()) {
            removeExcessBackups(s.options.filePath, s.options.backupCount);
        }
        s.enabled.store(options.enabled);
        s.level.store(static_cast<int>(options.level));
    }
    applyCategoryRules(options.enabled ? options.level : LogLevel::Info);
}

void ApplicationLog::uninstall()
{
    LogState &s = state();
    if (!s.installed.exchange(false)) {
        return;
    }
    qInstallMessageHandler(s.previous.exchange(nullptr));
    const std::lock_guard lock(s.mutex);
    s.file.close();
    s.enabled.store(false);
    s.options = {};
    s.lastError.clear();
    s.sinceOpenFailure.invalidate();
    s.rotationRetrySize = 0;
}

bool ApplicationLog::isInstalled() noexcept
{
    return state().installed.load();
}

bool ApplicationLog::writes(LogLevel level) noexcept
{
    const LogState &s = state();
    return s.installed.load() && s.enabled.load() &&
           static_cast<int>(level) >= s.level.load();
}

QString ApplicationLog::filePath()
{
    LogState &s = state();
    const std::lock_guard lock(s.mutex);
    return s.options.filePath;
}

QString ApplicationLog::lastError()
{
    LogState &s = state();
    const std::lock_guard lock(s.mutex);
    return s.lastError;
}

} // namespace ketupaview
