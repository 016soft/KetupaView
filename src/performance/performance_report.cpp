#include "performance_report.h"

#include "process_memory.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QSysInfo>

#include <algorithm>
#include <limits>

namespace ketupaview::ui {
namespace {

// Commands that open or switch to another folder or archive. Their groups are
// also summarized per collection format in "collection_changes".
bool changesCollection(const QString &kind)
{
    return kind == QLatin1StringView("open_source") || kind == QLatin1StringView("open_image") ||
           kind == QLatin1StringView("next_collection") ||
           kind == QLatin1StringView("previous_collection");
}

QString orUnknown(const QString &value)
{
    return value.isEmpty() ? QStringLiteral("unknown") : value;
}

qint64 saturatingAdd(qint64 total, qint64 value)
{
    if (value > 0 && total > std::numeric_limits<qint64>::max() - value) {
        return std::numeric_limits<qint64>::max();
    }
    return total + value;
}

} // namespace

PerformanceReport::PerformanceReport()
    : startedUtc_(QDateTime::currentDateTimeUtc())
{
}

void PerformanceReport::accept(NavigationTraceRecord record, bool critical) noexcept
{
    Q_UNUSED(critical)
    try {
        std::lock_guard lock(mutex_);
        switch (record.type) {
        case NavigationTraceRecord::Type::SessionStart:
            build_ = record.build;
            break;
        case NavigationTraceRecord::Type::Event:
            addEvent(record);
            break;
        case NavigationTraceRecord::Type::OperationEnd:
            addOperation(record);
            break;
        case NavigationTraceRecord::Type::Context:
            context_.changes += context_.known ? 1 : 0;
            context_.known = true;
            context_.autoOrientation = record.autoOrientation;
            context_.scalingMode = record.scalingMode;
            context_.scaledImageCacheEnabled = record.scaledImageCacheEnabled;
            context_.archiveEntryLimitBytes = record.archiveEntryLimitBytes;
            context_.decodedCacheCostKiB = record.decodedCacheCostKiB;
            context_.scaledCacheCostKiB = record.scaledCacheCostKiB;
            context_.decodedCacheBudgetKiB = record.decodedCacheBudgetKiB;
            context_.scaledCacheBudgetKiB = record.scaledCacheBudgetKiB;
            context_.reducedDecoding = record.reducedDecoding;
            context_.prefetchPagesAhead = record.prefetchPagesAhead;
            context_.prefetchThreads = record.prefetchThreads;
            context_.prefetchMemoryPercent = record.prefetchMemoryPercent;
            break;
        case NavigationTraceRecord::Type::SessionEnd:
            durationNs_ = record.timestampNs;
            incompleteOperations_ = record.incompleteOperations;
            duplicateCompletions_ = record.duplicateCompletions;
            recorderErrors_ = record.writerErrors;
            endedUtc_ = QDateTime::currentDateTimeUtc();
            break;
        }
    } catch (...) {
        ++failedRecords_;
    }
}

void PerformanceReport::close(qint64 timeoutMilliseconds) noexcept
{
    // Nothing is buffered: the statistics are complete once the session ends.
    Q_UNUSED(timeoutMilliseconds)
}

void PerformanceReport::addMemorySample(const MemorySample &sample,
                                        int sampleIntervalMilliseconds) noexcept
{
    try {
        std::lock_guard lock(mutex_);
        memory_.add(sample);
        memorySampleIntervalMs_ = sampleIntervalMilliseconds;
    } catch (...) {
        ++failedRecords_;
    }
}

void PerformanceReport::addEvent(const NavigationTraceRecord &record)
{
    media_.addEvent(record);
    // Bookkeeping markers repeat what the operation groups already count.
    if (record.stage == NavigationPerfStage::OperationStart ||
        record.stage == NavigationPerfStage::CommandReceived ||
        record.stage == NavigationPerfStage::OperationCompleted) {
        return;
    }
    StageStatistics &stage = stages_[{record.stage, record.thread}];
    ++stage.count;
    if (record.durationNs > 0) {
        stage.durations.add(record.durationNs);
    }
    stage.amountSum = saturatingAdd(stage.amountSum, std::max<qint64>(0, record.amount));
    stage.amountMax = std::max(stage.amountMax, record.amount);
}

void PerformanceReport::addOperation(const NavigationTraceRecord &record)
{
    ++operations_;
    media_.addOperation(record);
    OperationGroup &group = groups_[{orUnknown(record.kind),
                                     record.collectionFormat.isEmpty()
                                         ? QStringLiteral("none")
                                         : record.collectionFormat,
                                     orUnknown(record.inProcessCacheState)}];
    ++group.count;
    ++group.outcomes[orUnknown(record.outcome)];
    if (record.outcome != QLatin1StringView("success")) {
        return;
    }
    if (record.commandToImageSetNs >= 0) {
        group.commandToImageSet.add(record.commandToImageSetNs);
    }
    if (record.commandToFirstPaintNs >= 0) {
        group.commandToFirstPaint.add(record.commandToFirstPaintNs);
    }
    if (record.imageSetToFirstPaintNs >= 0) {
        group.imageSetToFirstPaint.add(record.imageSetToFirstPaintNs);
    }
}

qint64 PerformanceReport::operationCount() const
{
    std::lock_guard lock(mutex_);
    return operations_;
}

QJsonObject PerformanceReport::sessionJson() const
{
    QJsonObject session;
    session.insert(QStringLiteral("started_utc"), startedUtc_.toString(Qt::ISODate));
    const QDateTime ended = endedUtc_.isValid() ? endedUtc_ : QDateTime::currentDateTimeUtc();
    session.insert(QStringLiteral("ended_utc"), ended.toString(Qt::ISODate));
    session.insert(QStringLiteral("duration_s"), static_cast<double>(durationNs_ / 1'000'000) / 1000.0);
    session.insert(QStringLiteral("operations"), operations_);
    session.insert(QStringLiteral("incomplete_operations"), incompleteOperations_);
    session.insert(QStringLiteral("duplicate_completions"), duplicateCompletions_);
    session.insert(QStringLiteral("recorder_errors"),
                   saturatingAdd(recorderErrors_, failedRecords_));
    return session;
}

QJsonObject PerformanceReport::collectionChangesJson() const
{
    struct FormatSummary final {
        qint64 count = 0;
        std::map<QString, qint64> outcomes;
        std::map<QString, qint64> cacheStates;
    };
    std::map<QString, FormatSummary> formats;
    for (const auto &[key, group] : groups_) {
        const auto &[kind, format, cacheState] = key;
        if (!changesCollection(kind)) {
            continue;
        }
        FormatSummary &summary = formats[format];
        summary.count += group.count;
        summary.cacheStates[cacheState] += group.count;
        for (const auto &[outcome, count] : group.outcomes) {
            summary.outcomes[outcome] += count;
        }
    }
    QJsonObject result;
    for (const auto &[format, summary] : formats) {
        QJsonObject outcomes;
        for (const auto &[outcome, count] : summary.outcomes) {
            outcomes.insert(outcome, count);
        }
        QJsonObject cacheStates;
        for (const auto &[state, count] : summary.cacheStates) {
            cacheStates.insert(state, count);
        }
        result.insert(format, QJsonObject{{QStringLiteral("count"), summary.count},
                                          {QStringLiteral("outcomes"), outcomes},
                                          {QStringLiteral("in_process_cache_states"),
                                           cacheStates}});
    }
    return result;
}

QJsonObject PerformanceReport::toJson() const
{
    std::lock_guard lock(mutex_);
    QJsonObject report;
    report.insert(QStringLiteral("report"), QStringLiteral("ketupaview_performance_diagnostics"));
    report.insert(QStringLiteral("schema"), 3);
    report.insert(QStringLiteral("app_version"), QCoreApplication::applicationVersion());
    report.insert(QStringLiteral("build"), build_);
    report.insert(QStringLiteral("qt"), QString::fromLatin1(qVersion()));
    report.insert(QStringLiteral("os"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("cpu_architecture"), QSysInfo::currentCpuArchitecture());
    report.insert(QStringLiteral("notes"),
                  QJsonArray{
                      QStringLiteral("Contains no file, folder or archive names or paths."),
                      QStringLiteral("Durations are in milliseconds, sizes in bytes or pixels; "
                                     "sum and mean are exact."),
                      QStringLiteral("Latencies are for successful commands only; "
                                     "percentiles are approximate (within about 6%)."),
                      QStringLiteral("Stage durations overlap when work runs concurrently; "
                                     "do not add them up."),
                      QStringLiteral("first_paint is the first Qt paint after an image is "
                                     "set; display presentation is not measured."),
                      QStringLiteral("Memory is sampled periodically; only "
                                     "process_peak_resident_bytes catches spikes between "
                                     "samples, and it covers the whole process lifetime."),
                  });
    report.insert(QStringLiteral("session"), sessionJson());

    if (context_.known) {
        report.insert(
            QStringLiteral("settings"),
            QJsonObject{{QStringLiteral("auto_orientation"), context_.autoOrientation},
                        {QStringLiteral("scaling_mode"), context_.scalingMode},
                        {QStringLiteral("scaled_image_cache_enabled"),
                         context_.scaledImageCacheEnabled},
                        {QStringLiteral("archive_entry_limit_bytes"),
                         static_cast<qint64>(context_.archiveEntryLimitBytes)},
                        {QStringLiteral("decoded_cache_cost_kib"), context_.decodedCacheCostKiB},
                        {QStringLiteral("scaled_cache_cost_kib"), context_.scaledCacheCostKiB},
                        {QStringLiteral("decoded_cache_budget_kib"),
                         context_.decodedCacheBudgetKiB},
                        {QStringLiteral("scaled_cache_budget_kib"), context_.scaledCacheBudgetKiB},
                        {QStringLiteral("reduced_decoding"), context_.reducedDecoding},
                        {QStringLiteral("prefetch_pages_ahead"), context_.prefetchPagesAhead},
                        {QStringLiteral("prefetch_threads"), context_.prefetchThreads},
                        {QStringLiteral("prefetch_memory_percent"),
                         context_.prefetchMemoryPercent},
                        {QStringLiteral("changes_during_session"), context_.changes}});
    }

    QJsonArray commands;
    for (const auto &[key, group] : groups_) {
        const auto &[kind, format, cacheState] = key;
        QJsonObject outcomes;
        for (const auto &[outcome, count] : group.outcomes) {
            outcomes.insert(outcome, count);
        }
        commands.append(QJsonObject{
            {QStringLiteral("kind"), kind},
            {QStringLiteral("collection_format"), format},
            {QStringLiteral("in_process_cache_state"), cacheState},
            {QStringLiteral("count"), group.count},
            {QStringLiteral("outcomes"), outcomes},
            {QStringLiteral("command_to_image_set"), group.commandToImageSet.toDurationJson()},
            {QStringLiteral("command_to_first_paint"), group.commandToFirstPaint.toDurationJson()},
            {QStringLiteral("image_set_to_first_paint"), group.imageSetToFirstPaint.toDurationJson()},
        });
    }
    report.insert(QStringLiteral("commands"), commands);
    report.insert(QStringLiteral("collection_changes"), collectionChangesJson());
    report.insert(QStringLiteral("archives"), media_.archivesJson());
    report.insert(QStringLiteral("displayed_images"), media_.displayedImagesJson());
    report.insert(QStringLiteral("decoded_images"), media_.decodedImagesJson());
    report.insert(QStringLiteral("storage_reads"), media_.storageReadsJson());
    const QJsonObject memory =
        memory_.toJson(memorySampleIntervalMs_, readProcessMemory().peakResidentBytes);
    if (!memory.isEmpty()) {
        report.insert(QStringLiteral("memory"), memory);
    }

    QJsonArray stages;
    for (const auto &[key, statistics] : stages_) {
        QJsonObject stage{
            {QStringLiteral("stage"), QString::fromLatin1(navigationPerfStageName(key.first))},
            {QStringLiteral("thread"), QString::fromLatin1(navigationPerfThreadName(key.second))},
            {QStringLiteral("count"), statistics.count},
            {QStringLiteral("amount_sum"), statistics.amountSum},
            {QStringLiteral("amount_max"), statistics.amountMax},
        };
        if (statistics.durations.count() > 0) {
            stage.insert(QStringLiteral("duration"), statistics.durations.toDurationJson());
        }
        stages.append(stage);
    }
    report.insert(QStringLiteral("stages"), stages);
    return report;
}

} // namespace ketupaview::ui
