// Performance diagnostics (Preferences → Diagnostics): the in-memory report,
// its histogram, and the controller that writes reports beside the settings.
#include "image/image_loading_controller.h"
#include "performance/image_trace.h"
#include "performance/log_histogram.h"
#include "performance/navigation_trace_session.h"
#include "performance/performance_diagnostics.h"
#include "performance/performance_report.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>

#include <cmath>
#include <functional>
#include <iostream>

namespace {

using ketupaview::ui::NavigationPerformance;
using ketupaview::ui::NavigationPerfStage;
using ketupaview::ui::NavigationTraceSession;
using ketupaview::ui::PerformanceDiagnostics;
using ketupaview::ui::TraceOutcome;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return predicate();
}

bool near(qint64 actual, qint64 expected, double tolerance)
{
    return std::abs(static_cast<double>(actual - expected)) <=
           tolerance * static_cast<double>(expected);
}

QStringList reportFiles(const QString &directory)
{
    return QDir(directory).entryList({QStringLiteral("performance-*.json")}, QDir::Files,
                                     QDir::Name);
}

QJsonObject readReport(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

QJsonObject findEntry(const QJsonArray &entries,
                      std::initializer_list<std::pair<const char *, const char *>> fields)
{
    for (const QJsonValue &value : entries) {
        const QJsonObject entry = value.toObject();
        bool matches = true;
        for (const auto &[name, expected] : fields) {
            matches &= entry.value(QLatin1StringView(name)).toString() ==
                       QLatin1StringView(expected);
        }
        if (matches) {
            return entry;
        }
    }
    return {};
}

bool histogramTests()
{
    bool ok = true;
    ketupaview::ui::LogHistogram empty;
    ok &= check(empty.count() == 0 && empty.percentile(50) == -1 &&
                    empty.toDurationJson().value(QStringLiteral("p50_ms")).isNull(),
                "an empty histogram reports no percentiles");

    ketupaview::ui::LogHistogram histogram;
    for (int milliseconds = 1; milliseconds <= 1000; ++milliseconds) {
        histogram.add(qint64{milliseconds} * 1'000'000);
    }
    const QJsonObject json = histogram.toDurationJson();
    ok &= check(histogram.count() == 1000 &&
                    json.value(QStringLiteral("min_ms")).toDouble() == 1.0 &&
                    json.value(QStringLiteral("max_ms")).toDouble() == 1000.0 &&
                    std::abs(json.value(QStringLiteral("mean_ms")).toDouble() - 500.5) < 0.01,
                "count, minimum, maximum and mean are exact");
    ok &= check(near(histogram.percentile(50), 500'000'000, 0.07) &&
                    near(histogram.percentile(90), 900'000'000, 0.07) &&
                    near(histogram.percentile(99), 990'000'000, 0.07) &&
                    histogram.percentile(100) == 1'000'000'000,
                "percentiles are within the documented 6% bucket error");

    ketupaview::ui::LogHistogram extremes;
    extremes.add(-5);
    extremes.add(0);
    extremes.add(qint64{1} << 60);
    ok &= check(extremes.count() == 3 && extremes.percentile(0) == 0 &&
                    extremes.percentile(100) == (qint64{1} << 60),
                "negative, zero and huge durations stay in range");

    ketupaview::ui::LogHistogram bytes;
    bytes.add(1000);
    bytes.add(3000);
    const QJsonObject value = bytes.toValueJson();
    const QJsonObject duration = histogram.toDurationJson();
    ok &= check(value.value(QStringLiteral("sum")).toInteger() == 4000 &&
                    value.value(QStringLiteral("mean")).toInteger() == 2000 &&
                    value.value(QStringLiteral("max")).toInteger() == 3000 &&
                    duration.value(QStringLiteral("sum_ms")).toDouble() == 500500.0,
                "sizes and durations report an exact sum");

    using ketupaview::ui::imageFormatTraceCode;
    using ketupaview::ui::imageFormatTraceName;
    ok &= check(imageFormatTraceName(imageFormatTraceCode(QStringLiteral("JPG"))) == "jpeg" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("jpeg"))) == "jpeg" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("HEIC"))) == "heif" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("CR2"))) == "raw" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("WEBP"))) == "webp" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("video"))) ==
                        "other" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("MP4"), true)) ==
                        "video" &&
                    imageFormatTraceName(imageFormatTraceCode(QStringLiteral("my-secret"))) ==
                        "other",
                "image types map to a fixed vocabulary, anything else to other");
    return ok;
}

// A command through the real asynchronous image loader, with a fake archive
// whose names must not reach the report.
bool runLoaderCommand(const QString &archivePath)
{
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.getRevision = [](const QString &, ketupaview::CollectionKind,
                                const QStringList &) {
        return ketupaview::ui::CollectionRevision{64, 1234, true};
    };
    operations.decode = [](const ketupaview::ImageReference &, bool, std::int64_t) {
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(8, 6, QImage::Format_ARGB32);
        result.image.fill(Qt::green);
        result.format = QStringLiteral("JPEG");
        result.encodedBytes = 1234;
        return result;
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, std::move(operations));
    const auto operationId =
        NavigationTraceSession::beginCommand(QStringLiteral("next_page"),
                                             QStringLiteral("keyboard"));
    bool ready = false;
    loader.requestImage(
        {ketupaview::ui::toUtf8Path(archivePath),
         ketupaview::ui::toUtf8Path(QStringLiteral("private-member-name.png"))},
        false, false,
        [&ready, operationId](const ketupaview::ImageReference &,
                              ketupaview::ui::ImageDecodeResult result, bool, bool current) {
            ready = current && !result.image.isNull();
            NavigationPerformance::instant(operationId, NavigationPerfStage::CanvasImageSet);
            NavigationPerformance::instant(operationId, NavigationPerfStage::FirstPaint);
        },
        operationId);
    return waitUntil([&] { return ready; });
}

// Next collection into a cold ZIP: listed on the archive worker, then shown.
void runCollectionSwitch()
{
    const auto operationId = NavigationTraceSession::beginCommand(
        QStringLiteral("next_collection"), QStringLiteral("keyboard"));
    NavigationPerformance::instant(operationId, NavigationPerfStage::CollectionIntent, 1);
    NavigationPerformance::instant(operationId, NavigationPerfStage::CollectionFormat, 1);
    NavigationPerformance::instant(operationId, NavigationPerfStage::ListingCacheMiss);
    {
        NavigationPerformance::OperationScope scope(
            operationId, ketupaview::ui::NavigationPerfThread::ArchiveWorker);
        NavigationPerformance::duration(0, NavigationPerfStage::ArchiveList, 40'000'000, 120);
    }
    NavigationPerformance::instant(operationId, NavigationPerfStage::CanvasImageSet);
    NavigationPerformance::instant(operationId, NavigationPerfStage::FirstPaint);
}

// Previous collection into a 2 GiB RAR showing a 5000 x 7000 px JPEG.
void runLargeArchiveSwitch()
{
    const auto operationId = NavigationTraceSession::beginCommand(
        QStringLiteral("previous_collection"), QStringLiteral("keyboard"));
    NavigationPerformance::instant(operationId, NavigationPerfStage::CollectionFormat, 6);
    {
        NavigationPerformance::OperationScope scope(
            operationId, ketupaview::ui::NavigationPerfThread::ArchiveWorker);
        NavigationPerformance::instant(0, NavigationPerfStage::ArchiveTotalBytes,
                                       2048LL * 1024 * 1024, true);
    }
    NavigationPerformance::instant(operationId, NavigationPerfStage::DisplayedImageFormat,
                                   ketupaview::ui::imageFormatTraceCode(QStringLiteral("JPEG")));
    NavigationPerformance::instant(operationId, NavigationPerfStage::DisplayedContainerFormat, 6);
    NavigationPerformance::instant(operationId, NavigationPerfStage::ImagePixelWidth, 5000);
    NavigationPerformance::instant(operationId, NavigationPerfStage::ImagePixelHeight, 7000);
    NavigationPerformance::instant(operationId, NavigationPerfStage::CanvasImageSet);
    NavigationPerformance::instant(operationId, NavigationPerfStage::FirstPaint);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0-test"));
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    bool ok = histogramTests();

    const QString reports = temporary.filePath(QStringLiteral("settings/diagnostics"));
    PerformanceDiagnostics::install(reports);
    ok &= check(!PerformanceDiagnostics::isMeasuring() &&
                    NavigationTraceSession::beginCommand(QStringLiteral("next_page"),
                                                         QStringLiteral("keyboard")) == 0,
                "nothing is measured until performance diagnostics are enabled");

    // Enabled and disabled without a command: no report.
    PerformanceDiagnostics::configure(true);
    ok &= check(PerformanceDiagnostics::isMeasuring() && NavigationTraceSession::isRecording(),
                "enabling performance diagnostics starts an in-memory session");
    PerformanceDiagnostics::configure(false);
    ok &= check(!PerformanceDiagnostics::isMeasuring() && reportFiles(reports).isEmpty(),
                "a session without commands writes no report");

    // A --perf-log trace takes precedence.
    {
        NavigationTraceSession trace(temporary.filePath(QStringLiteral("trace.jsonl")),
                                     QStringLiteral("precedence"));
        PerformanceDiagnostics::configure(true);
        ok &= check(trace.isActive() && !PerformanceDiagnostics::isMeasuring(),
                    "diagnostics do not start while a --perf-log trace records");
    }

    // Older reports beyond the limit are pruned; other files are left alone.
    QDir().mkpath(reports);
    const QDateTime old = QDateTime::currentDateTime().addDays(-30);
    for (int index = 0; index < PerformanceDiagnostics::MaxKeptReports + 5; ++index) {
        QFile stale(QDir(reports).filePath(
            QStringLiteral("performance-20200101-0000%1.json").arg(index, 2, 10, QLatin1Char('0'))));
        if (!stale.open(QIODevice::WriteOnly) || stale.write("{}") != 2) {
            return 2;
        }
        stale.close();
        if (!stale.open(QIODevice::ReadWrite) ||
            !stale.setFileTime(old.addSecs(index), QFileDevice::FileModificationTime)) {
            return 2;
        }
    }
    QFile unrelated(QDir(reports).filePath(QStringLiteral("notes.txt")));
    if (!unrelated.open(QIODevice::WriteOnly) || unrelated.write("keep") != 4) {
        return 2;
    }
    unrelated.close();

    const QString archivePath =
        temporary.filePath(QStringLiteral("private-collection-name.zip"));
    {
        QFile archive(archivePath);
        if (!archive.open(QIODevice::WriteOnly) || archive.write("fake") != 4) {
            return 2;
        }
    }

    PerformanceDiagnostics::setCacheUseProvider([] {
        return PerformanceDiagnostics::CacheUse{3000, 500};
    });
    PerformanceDiagnostics::configure(true);
    ok &= check(PerformanceDiagnostics::isMeasuring(), "diagnostics start again afterwards");
    NavigationTraceSession::setRunContext(true, 1, 256LL * 1024 * 1024, 4096, 2048);
    runCollectionSwitch();
    runLargeArchiveSwitch();
    ok &= check(runLoaderCommand(archivePath),
                "a page command runs through the real asynchronous image loader");
    const auto opened = NavigationTraceSession::beginCommand(QStringLiteral("open_source"),
                                                             QStringLiteral("programmatic"));
    NavigationPerformance::instant(opened, NavigationPerfStage::CollectionFormat, 0);
    const auto boundary = NavigationTraceSession::beginCommand(QStringLiteral("next_page"),
                                                               QStringLiteral("keyboard"));
    NavigationTraceSession::completeOperation(boundary, TraceOutcome::Boundary);
    ok &= check(reportFiles(reports).size() == PerformanceDiagnostics::MaxKeptReports + 5,
                "measurements stay in memory until the session ends");

    PerformanceDiagnostics::setCacheUseProvider([] {
        return PerformanceDiagnostics::CacheUse{1000, 200};
    });
    PerformanceDiagnostics::shutdown();
    PerformanceDiagnostics::setCacheUseProvider({});
    const QString reportPath = PerformanceDiagnostics::lastReportPath();
    ok &= check(!PerformanceDiagnostics::isMeasuring() && QFileInfo(reportPath).isFile() &&
                    QFileInfo(reportPath).absolutePath() == QDir(reports).absolutePath(),
                "closing writes a report into the diagnostics folder");
    const QStringList kept = reportFiles(reports);
    ok &= check(kept.size() == PerformanceDiagnostics::MaxKeptReports &&
                    kept.contains(QFileInfo(reportPath).fileName()) &&
                    !kept.contains(QStringLiteral("performance-20200101-000000.json")) &&
                    QFileInfo::exists(QDir(reports).filePath(QStringLiteral("notes.txt"))),
                "only the newest reports are kept and other files are left alone");

    QFile reportFile(reportPath);
    const QByteArray text = reportFile.open(QIODevice::ReadOnly) ? reportFile.readAll() : QByteArray();
    ok &= check(!text.contains("private") && !text.contains(temporary.path().toUtf8()) &&
                    !text.contains(QDir::toNativeSeparators(temporary.path()).toUtf8()),
                "the report contains no file, member or folder names");

    const QJsonObject report = readReport(reportPath);
    const QJsonObject session = report.value(QStringLiteral("session")).toObject();
    ok &= check(report.value(QStringLiteral("schema")).toInt() == 3 &&
                    report.value(QStringLiteral("app_version")).toString() ==
                        QStringLiteral("0.0-test") &&
                    session.value(QStringLiteral("operations")).toInt() == 5 &&
                    session.value(QStringLiteral("incomplete_operations")).toInt() == 1,
                "the report summarizes the session, with unfinished commands as incomplete");
    ok &= check(report.value(QStringLiteral("settings")).toObject()
                        .value(QStringLiteral("scaling_mode")).toString() == QStringLiteral("smooth"),
                "the report records the settings that affect performance");

    const QJsonArray commands = report.value(QStringLiteral("commands")).toArray();
    const QJsonObject collectionSwitch =
        findEntry(commands, {{"kind", "next_collection"},
                             {"collection_format", "zip"},
                             {"in_process_cache_state", "cold_or_miss_observed"}});
    ok &= check(collectionSwitch.value(QStringLiteral("outcomes")).toObject()
                            .value(QStringLiteral("success")).toInt() == 1 &&
                    collectionSwitch.value(QStringLiteral("command_to_first_paint")).toObject()
                            .value(QStringLiteral("count")).toInt() == 1,
                "an archive change is grouped by format and cache state with its latency");
    const QJsonObject boundaryGroup = findEntry(commands, {{"kind", "next_page"},
                                                           {"collection_format", "none"},
                                                           {"in_process_cache_state",
                                                            "not_observed"}});
    ok &= check(boundaryGroup.value(QStringLiteral("outcomes")).toObject()
                            .value(QStringLiteral("boundary")).toInt() == 1 &&
                    boundaryGroup.value(QStringLiteral("command_to_first_paint")).toObject()
                            .value(QStringLiteral("count")).toInt() == 0,
                "non-success outcomes are counted without latencies");
    const QJsonObject changes = report.value(QStringLiteral("collection_changes")).toObject();
    ok &= check(changes.value(QStringLiteral("zip")).toObject()
                            .value(QStringLiteral("count")).toInt() == 1 &&
                    changes.value(QStringLiteral("folder")).toObject()
                            .value(QStringLiteral("outcomes")).toObject()
                            .value(QStringLiteral("incomplete")).toInt() == 1,
                "folder and archive changes are summarized per format");

    const QJsonArray stages = report.value(QStringLiteral("stages")).toArray();
    const QJsonObject archiveList =
        findEntry(stages, {{"stage", "archive_list"}, {"thread", "archive-worker"}});
    ok &= check(archiveList.value(QStringLiteral("count")).toInt() == 1 &&
                    archiveList.value(QStringLiteral("amount_sum")).toInt() == 120 &&
                    archiveList.value(QStringLiteral("duration")).toObject()
                            .value(QStringLiteral("max_ms")).toDouble() == 40.0,
                "pipeline stages are measured per thread with durations and amounts");
    ok &= check(!findEntry(stages, {{"stage", "image_decode"}}).isEmpty() &&
                    !findEntry(stages, {{"stage", "first_paint"}}).isEmpty() &&
                    findEntry(stages, {{"stage", "command_received"}}).isEmpty(),
                "loader stages are included and bookkeeping markers are not");

    const QJsonObject largeArchive =
        findEntry(report.value(QStringLiteral("archives")).toArray(),
                  {{"archive_format", "rar"}, {"size_class", "1_to_4_gib"}});
    ok &= check(largeArchive.value(QStringLiteral("count")).toInt() == 1 &&
                    largeArchive.value(QStringLiteral("archive_bytes")).toObject()
                            .value(QStringLiteral("max")).toInteger() == 2048LL * 1024 * 1024 &&
                    largeArchive.value(QStringLiteral("command_to_first_paint")).toObject()
                            .value(QStringLiteral("count")).toInt() == 1,
                "commands are grouped by archive type and size with their latency");
    const QJsonObject largeImage =
        findEntry(report.value(QStringLiteral("displayed_images")).toArray(),
                  {{"image_format", "jpeg"}, {"size_class", "32_mp_and_more"}});
    ok &= check(largeImage.value(QStringLiteral("count")).toInt() == 1 &&
                    largeImage.value(QStringLiteral("pixels")).toObject()
                            .value(QStringLiteral("max")).toInteger() == 35'000'000,
                "commands are grouped by the type and pixel size of the image they showed");
    const QJsonObject decoded =
        findEntry(report.value(QStringLiteral("decoded_images")).toArray(),
                  {{"image_format", "jpeg"}, {"size_class", "under_4_mp"}});
    ok &= check(decoded.value(QStringLiteral("count")).toInt() == 1 &&
                    decoded.value(QStringLiteral("encoded_bytes")).toObject()
                            .value(QStringLiteral("sum")).toInteger() == 1234 &&
                    decoded.value(QStringLiteral("width_px")).toObject()
                            .value(QStringLiteral("max")).toInteger() == 8 &&
                    decoded.value(QStringLiteral("decode")).toObject()
                            .value(QStringLiteral("count")).toInt() == 1,
                "each decode records its image type, file size, pixel size and time");

    const QJsonObject memory = report.value(QStringLiteral("memory")).toObject();
    const QJsonObject lastSample = memory.value(QStringLiteral("last_sample")).toObject();
    ok &= check(memory.value(QStringLiteral("sample_interval_ms")).toInt() ==
                        PerformanceDiagnostics::MemorySampleIntervalMilliseconds &&
                    memory.value(QStringLiteral("decoded_cache_peak_cost_kib")).toInt() == 3000 &&
                    memory.value(QStringLiteral("scaled_cache_peak_cost_kib")).toInt() == 500 &&
                    memory.value(QStringLiteral("caches_peak_cost_kib")).toInt() == 3500 &&
                    lastSample.value(QStringLiteral("decoded_cache_cost_kib")).toInt() == 1000 &&
                    lastSample.value(QStringLiteral("scaled_cache_cost_kib")).toInt() == 200,
                "memory samples record the caches' use at start, while measuring and at the end");
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    const QJsonObject atPeak = memory.value(QStringLiteral("at_sampled_resident_peak")).toObject();
    const qint64 peakResident = atPeak.value(QStringLiteral("resident_bytes")).toInteger();
    ok &= check(peakResident > 0 &&
                    memory.value(QStringLiteral("sampled_resident_bytes")).toObject()
                            .value(QStringLiteral("count")).toInt() >= 2 &&
                    memory.value(QStringLiteral("process_peak_resident_bytes")).toInteger() >=
                        peakResident &&
                    atPeak.value(QStringLiteral("resident_outside_caches_bytes")).toInteger() ==
                        peakResident - atPeak.value(QStringLiteral("decoded_cache_cost_kib"))
                                               .toInteger() * 1024 -
                            atPeak.value(QStringLiteral("scaled_cache_cost_kib")).toInteger() *
                                1024,
                "the report compares the process's resident memory with the caches' share");
#endif
    return ok ? 0 : 1;
}
