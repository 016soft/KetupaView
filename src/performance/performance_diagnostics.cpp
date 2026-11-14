#include "performance_diagnostics.h"

#include <ketupaview/core/viewer_preferences.h>

#include "navigation_trace_session.h"
#include "performance_report.h"
#include "process_memory.h"

#include <ketupaview/core/log_categories.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimer>

#include <algorithm>
#include <memory>

namespace ketupaview::ui {
namespace {

const QString ReportPrefix = QStringLiteral("performance-");
const QString ReportSuffix = QStringLiteral(".json");

struct DiagnosticsState final {
    QString directory;
    QString lastReport;
    std::shared_ptr<PerformanceReport> report;
    std::unique_ptr<NavigationTraceSession> session;
    std::unique_ptr<QTimer> memoryTimer;
    PerformanceDiagnostics::CacheUseProvider cacheUse;
};

DiagnosticsState &state()
{
    static DiagnosticsState value;
    return value;
}

// Opens a new report file named after the local time; never replaces one.
QString writeNewReport(const QString &directory, const QByteArray &contents)
{
    if (!QDir().mkpath(directory)) {
        return {};
    }
    const QString stamp =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    for (int attempt = 0; attempt < 100; ++attempt) {
        const QString name = ReportPrefix + stamp +
                             (attempt == 0 ? QString() : QStringLiteral("-%1").arg(attempt)) +
                             ReportSuffix;
        const QString path = QDir(directory).filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            if (QFileInfo::exists(path)) {
                continue;
            }
            return {};
        }
        if (file.write(contents) != contents.size() || !file.flush()) {
            file.close();
            (void)QFile::remove(path);
            return {};
        }
        return path;
    }
    return {};
}

// Keeps the newest MaxKeptReports reports. Only files this feature names
// (performance-*.json) are considered.
void pruneOldReports(const QString &directory)
{
    QFileInfoList reports = QDir(directory).entryInfoList(
        {ReportPrefix + QLatin1Char('*') + ReportSuffix}, QDir::Files | QDir::NoSymLinks);
    // Newest first; the time-stamped names break ties.
    std::sort(reports.begin(), reports.end(), [](const QFileInfo &left, const QFileInfo &right) {
        const QDateTime leftTime = left.lastModified();
        const QDateTime rightTime = right.lastModified();
        return leftTime != rightTime ? leftTime > rightTime : left.fileName() > right.fileName();
    });
    for (qsizetype index = PerformanceDiagnostics::MaxKeptReports; index < reports.size();
         ++index) {
        (void)QFile::remove(reports.at(index).absoluteFilePath());
    }
}

void finishMeasurement()
{
    DiagnosticsState &diagnostics = state();
    if (!diagnostics.session) {
        return;
    }
    diagnostics.memoryTimer.reset();
    // At exit the window and its caches are already gone; a sample then
    // would describe a process that is shutting down.
    if (diagnostics.cacheUse) {
        PerformanceDiagnostics::sampleMemory();
    }
    // Destroying the session closes still-running commands as incomplete and
    // delivers its session_end record to the report.
    diagnostics.session.reset();
    const std::shared_ptr<PerformanceReport> report = std::move(diagnostics.report);
    if (!report || report->operationCount() == 0) {
        qCInfo(lcKetupaApp) << "Performance diagnostics stopped; no commands were measured";
        return;
    }
    const QByteArray contents = QJsonDocument(report->toJson()).toJson(QJsonDocument::Indented);
    const QString path = writeNewReport(diagnostics.directory, contents);
    if (path.isEmpty()) {
        qCWarning(lcKetupaApp) << "Could not write the performance diagnostics report to"
                               << QDir::toNativeSeparators(diagnostics.directory);
        return;
    }
    diagnostics.lastReport = path;
    pruneOldReports(diagnostics.directory);
    qCInfo(lcKetupaApp) << "Performance diagnostics report written:"
                        << QDir::toNativeSeparators(path);
}

} // namespace

void PerformanceDiagnostics::install(const QString &reportDirectory)
{
    state().directory = reportDirectory;
}

void PerformanceDiagnostics::configure(bool enabled)
{
    DiagnosticsState &diagnostics = state();
    if (!enabled) {
        finishMeasurement();
        return;
    }
    if (diagnostics.session || diagnostics.directory.isEmpty()) {
        return;
    }
    if (NavigationTraceSession::isRecording()) {
        qCInfo(lcKetupaApp)
            << "Performance diagnostics not started: a --perf-log trace is recording";
        return;
    }
    auto report = std::make_shared<PerformanceReport>();
    auto session = std::make_unique<NavigationTraceSession>(
        report, QStringLiteral("diagnostics"), QStringLiteral("diagnostics"));
    if (!session->isActive()) {
        return;
    }
    diagnostics.report = std::move(report);
    diagnostics.session = std::move(session);
    diagnostics.memoryTimer = std::make_unique<QTimer>();
    diagnostics.memoryTimer->setInterval(MemorySampleIntervalMilliseconds);
    QObject::connect(diagnostics.memoryTimer.get(), &QTimer::timeout,
                     &PerformanceDiagnostics::sampleMemory);
    diagnostics.memoryTimer->start();
    sampleMemory();
    qCInfo(lcKetupaApp) << "Performance diagnostics started";
}

void PerformanceDiagnostics::shutdown()
{
    finishMeasurement();
}

void PerformanceDiagnostics::setCacheUseProvider(CacheUseProvider provider)
{
    state().cacheUse = std::move(provider);
}

void PerformanceDiagnostics::sampleMemory()
{
    DiagnosticsState &diagnostics = state();
    if (!diagnostics.report) {
        return;
    }
    MemorySample sample;
    sample.process = readProcessMemory();
    if (diagnostics.cacheUse) {
        const CacheUse use = diagnostics.cacheUse();
        sample.decodedCacheCostKiB = use.decodedCacheCostKiB;
        sample.scaledCacheCostKiB = use.scaledCacheCostKiB;
    }
    diagnostics.report->addMemorySample(sample, MemorySampleIntervalMilliseconds);
}

bool PerformanceDiagnostics::isMeasuring()
{
    return state().session != nullptr;
}

QString PerformanceDiagnostics::reportDirectory()
{
    return state().directory;
}

QString PerformanceDiagnostics::lastReportPath()
{
    return state().lastReport;
}

TraceRunContext traceRunContext(const ketupaview::ViewerPreferences &preferences,
                                int decodedCacheCostKiB, int scaledCacheCostKiB)
{
    TraceRunContext context;
    context.autoOrientation = preferences.autoOrientation;
    context.scalingMode = static_cast<int>(preferences.imageScalingMode);
    context.archiveEntryLimitBytes =
        static_cast<std::int64_t>(preferences.archiveImageEntryLimitMiB) * 1024LL * 1024LL;
    context.decodedCacheCostKiB = decodedCacheCostKiB;
    context.scaledCacheCostKiB = scaledCacheCostKiB;
    const ketupaview::ImageCacheBudgets budgets = ketupaview::splitCacheBudget(preferences);
    context.decodedCacheBudgetKiB = budgets.decodedImagesKiB;
    context.scaledCacheBudgetKiB = budgets.scaledImagesKiB;
    context.reducedDecoding = static_cast<int>(preferences.reducedDecoding);
    context.prefetchPagesAhead = preferences.prefetchPagesAhead;
    context.prefetchThreads = preferences.prefetchThreads;
    context.prefetchMemoryPercent = preferences.prefetchMemoryPercent;
    return context;
}

} // namespace ketupaview::ui
