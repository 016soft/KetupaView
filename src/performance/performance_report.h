#pragma once

#include "log_histogram.h"
#include "media_statistics.h"
#include "memory_statistics.h"
#include "navigation_trace_record.h"

#include <QDateTime>
#include <QJsonObject>
#include <QString>

#include <map>
#include <mutex>
#include <tuple>
#include <utility>

namespace ketupaview::ui {

// In-memory sink for the performance diagnostics enabled in Preferences.
// Instead of keeping every record it folds them into bounded statistics:
//
// - per command kind, collection format and in-process cache state: the
//   outcomes and the command → image set → first paint latencies, so folder
//   and archive changes can be compared by format and cold/warm cache;
// - per pipeline stage and thread: how often it ran, its duration
//   distribution and the sum/maximum of its amount (bytes, calls, pixels);
// - the images and archives worked with, by type and size (MediaStatistics);
// - the process's memory and the image caches' share of it, sampled
//   periodically by PerformanceDiagnostics (MemoryStatistics).
//
// Records carry no paths or names, and the report adds none: it holds only
// stage/command identifiers, format categories, counts and timings.
class PerformanceReport final : public NavigationTraceSink {
public:
    PerformanceReport();

    void accept(NavigationTraceRecord record, bool critical) noexcept override;
    void close(qint64 timeoutMilliseconds) noexcept override;
    // Any thread; the interval is only reported.
    void addMemorySample(const MemorySample &sample, int sampleIntervalMilliseconds) noexcept;

    // Commands seen so far; a session without any is not worth a report.
    [[nodiscard]] qint64 operationCount() const;
    [[nodiscard]] QJsonObject toJson() const;

private:
    struct OperationGroup final {
        std::map<QString, qint64> outcomes;
        qint64 count = 0;
        // Latencies of successful commands only, as the JSONL summarizer does.
        LogHistogram commandToImageSet;
        LogHistogram commandToFirstPaint;
        LogHistogram imageSetToFirstPaint;
    };
    struct StageStatistics final {
        qint64 count = 0;
        LogHistogram durations;
        qint64 amountSum = 0;
        qint64 amountMax = 0;
    };
    struct RunContext final {
        bool known = false;
        bool autoOrientation = false;
        QString scalingMode;
        bool scaledImageCacheEnabled = true;
        std::int64_t archiveEntryLimitBytes = -1;
        int decodedCacheCostKiB = -1;
        int scaledCacheCostKiB = -1;
        int decodedCacheBudgetKiB = -1;
        int scaledCacheBudgetKiB = -1;
        QString reducedDecoding;
        int prefetchPagesAhead = -1;
        int prefetchThreads = -1;
        int prefetchMemoryPercent = -1;
        qint64 changes = 0;
    };
    // kind, collection format, in-process cache state
    using GroupKey = std::tuple<QString, QString, QString>;
    using StageKey = std::pair<NavigationPerfStage, NavigationPerfThread>;

    void addOperation(const NavigationTraceRecord &record);
    void addEvent(const NavigationTraceRecord &record);
    [[nodiscard]] QJsonObject sessionJson() const;
    [[nodiscard]] QJsonObject collectionChangesJson() const;

    mutable std::mutex mutex_;
    QDateTime startedUtc_;
    QDateTime endedUtc_;
    QString build_;
    qint64 durationNs_ = 0;
    qint64 operations_ = 0;
    qint64 failedRecords_ = 0;
    qint64 incompleteOperations_ = 0;
    qint64 duplicateCompletions_ = 0;
    qint64 recorderErrors_ = 0;
    RunContext context_;
    std::map<GroupKey, OperationGroup> groups_;
    std::map<StageKey, StageStatistics> stages_;
    MediaStatistics media_;
    MemoryStatistics memory_;
    int memorySampleIntervalMs_ = 0;
};

} // namespace ketupaview::ui
