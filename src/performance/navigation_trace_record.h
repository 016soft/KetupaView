#pragma once

#include "navigation_performance.h"

#include <QString>

#include <cstdint>

namespace ketupaview::ui {

// One record produced by NavigationTraceSession. The session owns the
// operation bookkeeping; a NavigationTraceSink decides what to do with the
// records (stream them to a JSONL file, or aggregate them in memory).
struct NavigationTraceRecord final {
    enum class Type : quint8 { SessionStart, Event, OperationEnd, Context, SessionEnd };

    Type type = Type::Event;
    NavigationOperationId operationId = 0;
    qint64 timestampNs = 0;
    NavigationPerfStage stage = NavigationPerfStage::OperationStart;
    NavigationPerfThread thread = NavigationPerfThread::Other;
    quint32 threadIndex = 0;
    qint64 durationNs = 0;
    qint64 amount = 0;
    bool flag = false;
    QString sessionId;
    QString scenario;
    QString kind;
    QString input;
    QString outcome;
    QString inProcessCacheState;
    QString direction;
    QString collectionFormat;
    QString platform;
    QString build;
    QString errorCode;
    QString scalingMode;
    qint64 commandToImageSetNs = -1;
    qint64 commandToFirstPaintNs = -1;
    qint64 imageSetToFirstPaintNs = -1;
    qint64 operationAgeNs = -1;
    qint64 droppedEvents = 0;
    qint64 incompleteOperations = 0;
    qint64 duplicateCompletions = 0;
    qint64 queueWatermark = 0;
    qint64 writerErrors = 0;
    bool autoOrientation = false;
    bool imageCacheEnabled = true;
    bool scaledImageCacheEnabled = true;
    bool imageCacheHit = false;
    bool listingCacheHit = false;
    bool imageCacheMiss = false;
    bool listingCacheMiss = false;
    // operation_end: the largest archive the operation listed or read from,
    // and the type code and pixel size of the image it displayed (-1: none).
    qint64 archiveBytes = -1;
    // Where the displayed image came from ("folder", "zip", "rar", ...).
    QString containerFormat;
    qint64 imageFormat = -1;
    qint64 imageWidth = -1;
    qint64 imageHeight = -1;
    std::int64_t archiveEntryLimitBytes = -1;
    int decodedCacheCostKiB = -1;
    int scaledCacheCostKiB = -1;
    // Context: configured budgets and loading preferences.
    int decodedCacheBudgetKiB = -1;
    int scaledCacheBudgetKiB = -1;
    QString reducedDecoding;
    int prefetchPagesAhead = -1;
    int prefetchThreads = -1;
    int prefetchMemoryPercent = -1;
};

// The settings a trace session reports as its run context.
struct TraceRunContext final {
    bool autoOrientation = false;
    int scalingMode = 0;
    std::int64_t archiveEntryLimitBytes = -1;
    int decodedCacheCostKiB = -1;
    int scaledCacheCostKiB = -1;
    int decodedCacheBudgetKiB = -1;
    int scaledCacheBudgetKiB = -1;
    // 0 off, 1 fast formats, 2 all formats (ketupaview::ReducedDecoding).
    int reducedDecoding = 0;
    int prefetchPagesAhead = -1;
    int prefetchThreads = -1;
    int prefetchMemoryPercent = -1;
};

// Receives a session's records. accept() is called with the session's
// bookkeeping lock held, from the GUI and worker threads, so it must be quick
// and must not throw. close() is called once, after the last record.
class NavigationTraceSink {
public:
    virtual ~NavigationTraceSink() = default;

    virtual void accept(NavigationTraceRecord record, bool critical) noexcept = 0;
    virtual void close(qint64 timeoutMilliseconds) noexcept = 0;
    // Records the sink had to discard, its deepest queue and its write errors;
    // reported in the session_end record.
    [[nodiscard]] virtual qint64 droppedRecords() const noexcept { return 0; }
    [[nodiscard]] virtual qint64 queueWatermark() const noexcept { return 0; }
    [[nodiscard]] virtual qint64 writerErrors() const noexcept { return 0; }
};

} // namespace ketupaview::ui
