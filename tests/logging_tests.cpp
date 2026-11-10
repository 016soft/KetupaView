// ApplicationLog: file creation, format, levels, size rotation and retention,
// persistence across restarts, concurrent writers, disabled and unwritable
// logs, handler recursion, and the JPEG cancellation filter installed on top.
#include "image/cancelled_decode_log_filter.h"

#include <ketupaview/core/application_log.h>
#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/log_categories.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStringList>
#include <QTemporaryDir>

#include <atomic>
#include <iostream>
#include <thread>
#include <vector>

namespace {

using ketupaview::ApplicationLog;
using ketupaview::LogLevel;

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << std::endl;
    return condition;
}

QString readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QStringList lines(const QString &path)
{
    return readAll(path).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

// Records what reaches the handler installed before ApplicationLog (stderr's
// stand-in), so tests can check that messages are still forwarded.
std::atomic<int> forwardedCount{0};
std::atomic<bool> previousLogsItself{false};

void countingPreviousHandler(QtMsgType, const QMessageLogContext &, const QString &)
{
    ++forwardedCount;
    if (previousLogsItself.load()) {
        // A badly behaved previous handler that logs again.
        qWarning("message from inside the previous handler");
    }
}

ApplicationLog::Options options(const QString &path, qint64 maxBytes = 1024 * 1024,
                                int backups = 3, LogLevel level = LogLevel::Info)
{
    ApplicationLog::Options result;
    result.filePath = path;
    result.maxFileBytes = maxBytes;
    result.backupCount = backups;
    result.level = level;
    return result;
}

const QRegularExpression LinePattern(QStringLiteral(
    R"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} (debug|info|warning|critical|fatal) \[\d+:[0-9a-fx]+\] [\w.]+: )"));

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QTemporaryDir root;
    if (!root.isValid()) {
        return 1;
    }
    bool ok = true;
    qInstallMessageHandler(countingPreviousHandler);

    // Path beside the settings file.
    ok &= check(ketupaview::logFilePathForSettingsFile(root.filePath(QStringLiteral("cfg/KetupaView.ini"))) ==
                    QDir(root.filePath(QStringLiteral("cfg"))).filePath(QStringLiteral("KetupaView.log")),
                "the log file is KetupaView.log in the settings file's folder");

    // Creation, format, forwarding and level filtering.
    const QString basic = root.filePath(QStringLiteral("basic/KetupaView.log"));
    ApplicationLog::install(options(basic));
    forwardedCount = 0;
    qCInfo(lcKetupaApp, "hello %d", 42);
    qCDebug(lcKetupaVideo, "debug hidden at info level");
    qWarning("plain warning\nsecond line");
    {
        const QStringList written = lines(basic);
        ok &= check(QFileInfo::exists(basic), "the log file and its folder are created");
        ok &= check(written.size() == 3 && LinePattern.match(written.value(0)).hasMatch() &&
                        written.value(0).endsWith(QStringLiteral("ketupaview.app: hello 42")),
                    "lines carry millisecond time, level, process:thread and category");
        ok &= check(!readAll(basic).contains(QStringLiteral("debug hidden")),
                    "debug messages are not written at the Info level");
        ok &= check(written.value(2) == QStringLiteral("    second line"),
                    "continuation lines of a message are indented");
        ok &= check(forwardedCount.load() >= 2,
                    "messages still reach the previously installed handler (stderr)");
    }
    ApplicationLog::configure(options(basic, 1024 * 1024, 3, LogLevel::Debug));
    qCDebug(lcKetupaVideo, "debug shown at debug level");
    ok &= check(readAll(basic).contains(QStringLiteral("ketupaview.video: debug shown")),
                "the Debug level enables KetupaView's debug categories");
    ApplicationLog::configure(options(basic, 1024 * 1024, 3, LogLevel::Error));
    qWarning("warning below error level");
    qCritical("critical at error level");
    ok &= check(!readAll(basic).contains(QStringLiteral("below error")) &&
                    readAll(basic).contains(QStringLiteral("critical at error level")),
                "the Error level writes only critical messages");

    // Persistence across restarts: the log is appended to, never replaced.
    ApplicationLog::uninstall();
    qInstallMessageHandler(countingPreviousHandler);
    ApplicationLog::install(options(basic));
    qInfo("after restart");
    ok &= check(readAll(basic).contains(QStringLiteral("hello 42")) &&
                    readAll(basic).contains(QStringLiteral("after restart")),
                "a restarted log keeps earlier content and appends");

    // Rotation and retention with a small limit.
    const QString rotating = root.filePath(QStringLiteral("rotate/KetupaView.log"));
    constexpr qint64 SmallLimit = 2000;
    ApplicationLog::configure(options(rotating, SmallLimit, 3));
    for (int index = 0; index < 400; ++index) {
        qInfo("rotation line %04d padding padding padding", index);
    }
    {
        bool sizesOk = true;
        for (const QString &suffix : {QString(), QStringLiteral(".1"), QStringLiteral(".2"),
                                      QStringLiteral(".3")}) {
            const QFileInfo info(rotating + suffix);
            sizesOk &= info.exists() && info.size() <= SmallLimit && info.size() > 0;
        }
        ok &= check(sizesOk, "the active log and three backups exist, each within the limit");
        ok &= check(!QFileInfo::exists(rotating + QStringLiteral(".4")),
                    "no backup beyond the retained count is kept");
        ok &= check(readAll(rotating).contains(QStringLiteral("rotation line 0399")) &&
                        !readAll(rotating + QStringLiteral(".3")).contains(
                            QStringLiteral("rotation line 0000")),
                    "the newest lines are in the active log; the oldest were deleted");
        const QString newestBackup = readAll(rotating + QStringLiteral(".1"));
        const QString olderBackup = readAll(rotating + QStringLiteral(".2"));
        const auto firstNumber = [](const QString &text) {
            const auto match = QRegularExpression(QStringLiteral("rotation line (\\d{4})")).match(text);
            return match.hasMatch() ? match.captured(1).toInt() : -1;
        };
        ok &= check(firstNumber(olderBackup) >= 0 &&
                        firstNumber(olderBackup) < firstNumber(newestBackup),
                    ".1 is newer than .2 (backups move up on each rotation)");
    }
    // Lowering the retention deletes the now-excess backups at once.
    ApplicationLog::configure(options(rotating, SmallLimit, 1));
    ok &= check(QFileInfo::exists(rotating + QStringLiteral(".1")) &&
                    !QFileInfo::exists(rotating + QStringLiteral(".2")) &&
                    !QFileInfo::exists(rotating + QStringLiteral(".3")),
                "reducing the backup count removes older backups");
    // No backups: the active file is restarted instead.
    ApplicationLog::configure(options(rotating, SmallLimit, 0));
    for (int index = 0; index < 100; ++index) {
        qInfo("no backup line %04d padding padding padding", index);
    }
    ok &= check(QFileInfo(rotating).size() <= SmallLimit &&
                    !QFileInfo::exists(rotating + QStringLiteral(".1")),
                "with zero backups only the active log remains, within the limit");

    // Concurrent writers with rotation: every line stays whole.
    const QString threaded = root.filePath(QStringLiteral("threads/KetupaView.log"));
    constexpr int Threads = 8;
    constexpr int PerThread = 400;
    ApplicationLog::configure(options(threaded, 1024 * 1024 * 16, 3));
    {
        std::vector<std::thread> workers;
        for (int thread = 0; thread < Threads; ++thread) {
            workers.emplace_back([thread] {
                for (int index = 0; index < PerThread; ++index) {
                    qCInfo(lcKetupaVideo, "thread %d message %d", thread, index);
                }
            });
        }
        for (auto &worker : workers) {
            worker.join();
        }
        const QStringList written = lines(threaded);
        bool allWellFormed = true;
        for (const QString &line : written) {
            allWellFormed &= LinePattern.match(line).hasMatch();
        }
        ok &= check(written.size() == Threads * PerThread && allWellFormed,
                    "8 threads logging at once write every line whole");
    }
    const QString threadedRotation = root.filePath(QStringLiteral("threads-rotate/KetupaView.log"));
    ApplicationLog::configure(options(threadedRotation, 8192, 20));
    {
        std::vector<std::thread> workers;
        for (int thread = 0; thread < Threads; ++thread) {
            workers.emplace_back([thread] {
                for (int index = 0; index < 100; ++index) {
                    qCInfo(lcKetupaVideo, "rotating thread %d message %d", thread, index);
                }
            });
        }
        for (auto &worker : workers) {
            worker.join();
        }
        int total = 0;
        bool wellFormed = true;
        bool withinLimit = true;
        for (int index = 0; index <= 20; ++index) {
            const QString path =
                index == 0 ? threadedRotation : threadedRotation + QLatin1Char('.') + QString::number(index);
            withinLimit &= !QFileInfo::exists(path) || QFileInfo(path).size() <= 8192;
            for (const QString &line : lines(path)) {
                ++total;
                wellFormed &= LinePattern.match(line).hasMatch();
            }
        }
        ok &= check(total == Threads * 100 && wellFormed && withinLimit,
                    "rotation under concurrent writers loses or tears no line");
    }

    // Disabled logging writes nothing but still forwards messages.
    const QString disabledPath = root.filePath(QStringLiteral("disabled/KetupaView.log"));
    auto disabled = options(disabledPath);
    disabled.enabled = false;
    ApplicationLog::configure(disabled);
    forwardedCount = 0;
    qWarning("while disabled");
    ok &= check(!QFileInfo::exists(disabledPath) && forwardedCount.load() == 1 &&
                    !ApplicationLog::writes(LogLevel::Error),
                "disabled logging creates no file and still forwards messages");

    // An unwritable location: the parent "folder" is a regular file.
    QFile blocker(root.filePath(QStringLiteral("blocker")));
    (void)blocker.open(QIODevice::WriteOnly);
    blocker.close();
    ApplicationLog::configure(options(root.filePath(QStringLiteral("blocker/KetupaView.log"))));
    forwardedCount = 0;
    qWarning("cannot be written");
    qWarning("still cannot be written");
    ok &= check(!ApplicationLog::lastError().isEmpty() && forwardedCount.load() == 2,
                "an unwritable log records the error and keeps forwarding without crashing");

    // A previous handler that logs again does not recurse without end.
    const QString recursion = root.filePath(QStringLiteral("recursion/KetupaView.log"));
    ApplicationLog::configure(options(recursion));
    forwardedCount = 0;
    previousLogsItself = true;
    qWarning("outer message");
    previousLogsItself = false;
    // Qt itself prints a message logged from inside a handler straight to
    // stderr; ApplicationLog's own depth guard bounds it where Qt does not.
    ok &= check(forwardedCount.load() >= 1 && forwardedCount.load() <= 2 &&
                    lines(recursion).size() == 1,
                "messages logged by the previous handler are bounded and not written twice");

    // The JPEG cancellation filter, installed after the log, keeps those
    // warnings out of the file during a cancelled decode only.
    const QString filtered = root.filePath(QStringLiteral("filter/KetupaView.log"));
    ApplicationLog::configure(options(filtered));
    ketupaview::ui::installCancelledDecodeLogFilter();
    {
        static QLoggingCategory jpegCategory("qt.gui.imageio.jpeg");
        auto flag = ketupaview::makeCancellationFlag();
        flag->store(true);
        {
            ketupaview::CancellationScope scope(flag);
            qCWarning(jpegCategory, "Corrupt JPEG data: cancelled decode");
        }
        qCWarning(jpegCategory, "Corrupt JPEG data: real damage");
        const QString text = readAll(filtered);
        ok &= check(!text.contains(QStringLiteral("cancelled decode")) &&
                        text.contains(QStringLiteral("real damage")),
                    "cancelled JPEG warnings stay filtered; genuine ones are logged");
    }
    return ok ? 0 : 1;
}
