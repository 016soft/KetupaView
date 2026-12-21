#pragma once

#include "navigation_trace_record.h"
#include "trace_outcome.h"

#include <QString>

#include <atomic>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>

namespace ketupaview::ui {

// The bookkeeping of one trace session: turns commands, pipeline events and
// outcomes into NavigationTraceRecords for a sink. It tracks each open
// operation (direction, cache hits and misses, formats, first paint), ends
// an operation once (counting duplicate completions and noting late stale
// callbacks), and at shutdown reports the operations still open and the
// session totals. Thread-safe: pipeline events arrive from worker threads.
// NavigationTraceSession routes the static entry points to the active one.
class NavigationTraceRecorder final {
public:
    NavigationTraceRecorder(QString sessionId, QString scenario, qint64 epochNs,
                            std::shared_ptr<NavigationTraceSink> sink);

    NavigationTraceRecorder(const NavigationTraceRecorder &) = delete;
    NavigationTraceRecorder &operator=(const NavigationTraceRecorder &) = delete;

    // The session_start record; `mode` names the sink ("manual", ...).
    void recordSessionStart(const QString &mode);
    // A command opens operation `operationId`, received at `receivedNs`
    // (NavigationPerformance's monotonic clock).
    void addCommand(NavigationOperationId operationId, const QString &kind,
                    const QString &input, qint64 receivedNs);
    // A pipeline event; the first paint completes its operation as "success".
    void consume(const NavigationPerfEvent &event) noexcept;
    // Ends an open operation with `outcome` (see traceOutcomeName).
    void finish(NavigationOperationId operationId, const QString &outcome) noexcept;
    void setContext(const TraceRunContext &context);
    // Ends the open operations as "incomplete", writes session_end and closes
    // the sink. Later calls record nothing.
    void shutdown() noexcept;

private:
    struct Operation final {
        QString kind;
        QString input;
        qint64 receivedNs = 0;
        qint64 imageSetNs = -1;
        qint64 firstPaintNs = -1;
        QString direction;
        QString collectionFormat;
        bool imageCacheHit = false;
        bool listingCacheHit = false;
        bool imageCacheMiss = false;
        bool listingCacheMiss = false;
        qint64 archiveBytes = -1;
        QString containerFormat;
        qint64 imageFormat = -1;
        qint64 imageWidth = -1;
        qint64 imageHeight = -1;
    };

    // The terminal operation_end record, for a completed operation or one
    // still open at shutdown.
    [[nodiscard]] NavigationTraceRecord operationEnd(NavigationOperationId operationId,
                                                     const Operation &operation,
                                                     const QString &outcome,
                                                     qint64 endNs) const;
    [[nodiscard]] qint64 relativeTime(qint64 monotonicNs) const noexcept;

    static constexpr std::size_t MaxRememberedCompletions = 4096;

    QString sessionId_;
    QString scenario_;
    qint64 epochNs_ = 0;
    std::shared_ptr<NavigationTraceSink> sink_;
    std::mutex mutex_;
    std::map<NavigationOperationId, Operation> operations_;
    std::set<NavigationOperationId> completed_;
    std::deque<NavigationOperationId> completedOrder_;
    std::atomic<qint64> incompleteOperations_{0};
    std::atomic<qint64> duplicateCompletions_{0};
    std::atomic<qint64> callbackFailures_{0};
    bool closing_ = false;
};

} // namespace ketupaview::ui
