#include "navigation_trace_recorder.h"

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

QString platformName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("linux");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("other");
#endif
}

QString scalingModeName(int mode)
{
    switch (mode) {
    case 0: return QStringLiteral("fast");
    case 1: return QStringLiteral("smooth");
    case 2: return QStringLiteral("high_quality");
    default: return QStringLiteral("unknown");
    }
}

QString reducedDecodingName(int mode)
{
    switch (mode) {
    case 0: return QStringLiteral("off");
    case 1: return QStringLiteral("fast_formats");
    case 2: return QStringLiteral("all_formats");
    default: return QStringLiteral("unknown");
    }
}

// The CollectionFormat event codes (see sourceFormatTraceCode and
// collectionFormatTraceCode).
QString collectionFormatName(qint64 code)
{
    switch (code) {
    case 0: return QStringLiteral("folder");
    case 1: return QStringLiteral("zip");
    case 2: return QStringLiteral("cbz");
    case 3: return QStringLiteral("7z");
    case 4: return QStringLiteral("image");
    case 6: return QStringLiteral("rar");
    case 7: return QStringLiteral("cbr");
    default: return QStringLiteral("other");
    }
}

} // namespace

NavigationTraceRecorder::NavigationTraceRecorder(QString sessionId, QString scenario,
                                                 qint64 epochNs,
                                                 std::shared_ptr<NavigationTraceSink> sink)
    : sessionId_(std::move(sessionId))
    , scenario_(std::move(scenario))
    , epochNs_(epochNs)
    , sink_(std::move(sink))
{
}

void NavigationTraceRecorder::recordSessionStart(const QString &mode)
{
    std::lock_guard lock(mutex_);
    if (closing_ || !sink_) {
        return;
    }
    NavigationTraceRecord start;
    start.type = NavigationTraceRecord::Type::SessionStart;
    start.sessionId = sessionId_;
    start.scenario = scenario_;
    start.kind = mode;
#if defined(KETUPAVIEW_BUILD_ID)
    start.build = QStringLiteral(KETUPAVIEW_BUILD_ID);
#else
    start.build = QStringLiteral("source-build");
#endif
    start.platform = platformName();
    sink_->accept(std::move(start), true);
}

NavigationTraceRecord NavigationTraceRecorder::operationEnd(NavigationOperationId operationId,
                                                           const Operation &operation,
                                                           const QString &outcome,
                                                           qint64 endNs) const
{
    NavigationTraceRecord record;
    record.type = NavigationTraceRecord::Type::OperationEnd;
    record.operationId = operationId;
    record.timestampNs = relativeTime(endNs);
    record.sessionId = sessionId_;
    record.kind = operation.kind;
    record.input = operation.input;
    record.outcome = outcome;
    record.direction = operation.direction;
    record.collectionFormat = operation.collectionFormat;
    record.operationAgeNs =
        std::max<qint64>(0, relativeTime(endNs) - operation.receivedNs);
    record.imageCacheHit = operation.imageCacheHit;
    record.listingCacheHit = operation.listingCacheHit;
    record.imageCacheMiss = operation.imageCacheMiss;
    record.listingCacheMiss = operation.listingCacheMiss;
    record.archiveBytes = operation.archiveBytes;
    record.containerFormat = operation.containerFormat;
    record.imageFormat = operation.imageFormat;
    record.imageWidth = operation.imageWidth;
    record.imageHeight = operation.imageHeight;
    const bool anyHit = operation.imageCacheHit || operation.listingCacheHit;
    const bool anyMiss = operation.imageCacheMiss || operation.listingCacheMiss;
    record.inProcessCacheState = anyHit && anyMiss
                                     ? QStringLiteral("mixed_hits_and_misses")
                                 : anyHit ? QStringLiteral("warm_hit_observed")
                                 : anyMiss ? QStringLiteral("cold_or_miss_observed")
                                           : QStringLiteral("not_observed");
    if (operation.imageSetNs >= operation.receivedNs) {
        record.commandToImageSetNs = operation.imageSetNs - operation.receivedNs;
    }
    if (operation.firstPaintNs >= operation.receivedNs) {
        record.commandToFirstPaintNs = operation.firstPaintNs - operation.receivedNs;
    }
    if (operation.firstPaintNs >= operation.imageSetNs && operation.imageSetNs >= 0) {
        record.imageSetToFirstPaintNs = operation.firstPaintNs - operation.imageSetNs;
    }
    return record;
}

qint64 NavigationTraceRecorder::relativeTime(qint64 monotonicNs) const noexcept
{
    return std::max<qint64>(0, monotonicNs - epochNs_);
}

void NavigationTraceRecorder::consume(const NavigationPerfEvent &event) noexcept
{
    try {
        bool shouldComplete = false;
        {
            // This lock only protects operation bookkeeping and a bounded
            // in-memory enqueue. It is never held across serialization or
            // file writes, so transient worker contention is not a reason
            // to discard diagnostic stages.
            std::lock_guard lock(mutex_);
            if (closing_ || !sink_) {
                return;
            }
            const qint64 timestamp = relativeTime(event.timestampNs);
            NavigationTraceRecord record;
            record.type = NavigationTraceRecord::Type::Event;
            record.operationId = event.operationId;
            record.timestampNs = timestamp;
            record.stage = event.stage;
            record.thread = event.thread;
            record.threadIndex = event.threadIndex;
            record.durationNs = event.durationNs;
            record.amount = event.amount;
            record.flag = event.flag;
            record.sessionId = sessionId_;
            if (event.operationId != 0) {
                const auto operation = operations_.find(event.operationId);
                if (operation != operations_.end()) {
                    if (event.stage == NavigationPerfStage::CollectionIntent) {
                        operation->second.direction = event.amount > 0
                                                          ? QStringLiteral("next")
                                                          : QStringLiteral("previous");
                    } else if (event.stage == NavigationPerfStage::CollectionFormat) {
                        operation->second.collectionFormat =
                            collectionFormatName(event.amount);
                    }
                    switch (event.stage) {
                    case NavigationPerfStage::ArchiveTotalBytes:
                        operation->second.archiveBytes =
                            std::max(operation->second.archiveBytes, event.amount);
                        break;
                    case NavigationPerfStage::DisplayedContainerFormat:
                        operation->second.containerFormat =
                            collectionFormatName(event.amount);
                        break;
                    case NavigationPerfStage::DisplayedImageFormat:
                        operation->second.imageFormat = event.amount;
                        break;
                    case NavigationPerfStage::ImagePixelWidth:
                        operation->second.imageWidth = event.amount;
                        break;
                    case NavigationPerfStage::ImagePixelHeight:
                        operation->second.imageHeight = event.amount;
                        break;
                    default:
                        break;
                    }
                    if (event.stage == NavigationPerfStage::ImageCacheHit) {
                        operation->second.imageCacheHit = true;
                    } else if (event.stage == NavigationPerfStage::ImageCacheMiss) {
                        operation->second.imageCacheMiss = true;
                    } else if (event.stage == NavigationPerfStage::ListingCacheHit) {
                        operation->second.listingCacheHit = true;
                    } else if (event.stage == NavigationPerfStage::ListingCacheMiss) {
                        operation->second.listingCacheMiss = true;
                    }
                    if (event.stage == NavigationPerfStage::CanvasImageSet &&
                        operation->second.imageSetNs < 0) {
                        operation->second.imageSetNs = timestamp;
                    } else if (event.stage == NavigationPerfStage::FirstPaint &&
                               operation->second.firstPaintNs < 0) {
                        operation->second.firstPaintNs = timestamp;
                        shouldComplete = true;
                    }
                }
            }
            sink_->accept(std::move(record), false);
        }
        if (shouldComplete) {
            finish(event.operationId, QStringLiteral("success"));
        }
    } catch (...) {
        callbackFailures_.fetch_add(1, std::memory_order_relaxed);
    }
}

void NavigationTraceRecorder::finish(NavigationOperationId operationId,
                                     const QString &outcome) noexcept
{
    if (operationId == 0) {
        return;
    }
    try {
        std::lock_guard lock(mutex_);
        if (closing_ || !sink_) {
            return;
        }
        if (completed_.contains(operationId)) {
            duplicateCompletions_.fetch_add(1, std::memory_order_relaxed);
            if (outcome == traceOutcomeName(TraceOutcome::CancelledStale) && sink_) {
                NavigationTraceRecord late;
                late.type = NavigationTraceRecord::Type::Event;
                late.operationId = operationId;
                late.timestampNs = relativeTime(NavigationPerformance::nowNs());
                late.stage = NavigationPerfStage::LateStaleCallback;
                late.thread = NavigationPerfThread::Gui;
                late.outcome = outcome;
                late.sessionId = sessionId_;
                sink_->accept(std::move(late), false);
            }
            return;
        }
        const auto found = operations_.find(operationId);
        if (found == operations_.end()) {
            return;
        }
        completed_.insert(operationId);
        completedOrder_.push_back(operationId);
        if (completedOrder_.size() > MaxRememberedCompletions) {
            completed_.erase(completedOrder_.front());
            completedOrder_.pop_front();
        }
        const Operation operation = found->second;
        operations_.erase(found);
        const qint64 endNs = NavigationPerformance::nowNs();
        NavigationTraceRecord marker;
        marker.type = NavigationTraceRecord::Type::Event;
        marker.operationId = operationId;
        marker.timestampNs = relativeTime(endNs);
        marker.stage = NavigationPerfStage::OperationCompleted;
        marker.thread = NavigationPerfThread::Gui;
        marker.sessionId = sessionId_;
        marker.outcome = outcome;
        sink_->accept(std::move(marker), true);

        sink_->accept(operationEnd(operationId, operation, outcome, endNs), true);
        if (outcome == QStringLiteral("incomplete")) {
            incompleteOperations_.fetch_add(1, std::memory_order_relaxed);
        }
    } catch (...) {
        callbackFailures_.fetch_add(1, std::memory_order_relaxed);
    }
}

void NavigationTraceRecorder::addCommand(NavigationOperationId operationId,
                                         const QString &kindValue, const QString &inputValue,
                                         qint64 receivedNs)
{
    std::lock_guard lock(mutex_);
    if (closing_ || !sink_ || operationId == 0) {
        return;
    }
    operations_.emplace(operationId,
                       Operation{kindValue, inputValue, relativeTime(receivedNs), -1, -1});
    Operation &operation = operations_.at(operationId);
    if (kindValue.startsWith(QStringLiteral("next")) ||
        kindValue == QStringLiteral("last_page")) {
        operation.direction = QStringLiteral("next");
    } else if (kindValue.startsWith(QStringLiteral("previous")) ||
               kindValue == QStringLiteral("first_page")) {
        operation.direction = QStringLiteral("previous");
    }
    NavigationTraceRecord record;
    record.type = NavigationTraceRecord::Type::Event;
    record.operationId = operationId;
    record.timestampNs = relativeTime(receivedNs);
    record.stage = NavigationPerfStage::CommandReceived;
    record.thread = NavigationPerfThread::Gui;
    record.sessionId = sessionId_;
    record.kind = kindValue;
    record.input = inputValue;
    sink_->accept(std::move(record), true);
}

void NavigationTraceRecorder::setContext(const TraceRunContext &context)
{
    std::lock_guard lock(mutex_);
    if (closing_ || !sink_) {
        return;
    }
    NavigationTraceRecord record;
    record.type = NavigationTraceRecord::Type::Context;
    record.timestampNs = relativeTime(NavigationPerformance::nowNs());
    record.sessionId = sessionId_;
    record.autoOrientation = context.autoOrientation;
    record.scalingMode = scalingModeName(context.scalingMode);
    record.imageCacheEnabled = true;
    record.scaledImageCacheEnabled =
        qEnvironmentVariableIntValue("KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE") != 1;
    record.archiveEntryLimitBytes = context.archiveEntryLimitBytes;
    record.decodedCacheCostKiB = context.decodedCacheCostKiB;
    record.scaledCacheCostKiB = context.scaledCacheCostKiB;
    record.decodedCacheBudgetKiB = context.decodedCacheBudgetKiB;
    record.scaledCacheBudgetKiB = context.scaledCacheBudgetKiB;
    record.reducedDecoding = reducedDecodingName(context.reducedDecoding);
    record.prefetchPagesAhead = context.prefetchPagesAhead;
    record.prefetchThreads = context.prefetchThreads;
    record.prefetchMemoryPercent = context.prefetchMemoryPercent;
    sink_->accept(std::move(record), true);
}

void NavigationTraceRecorder::shutdown() noexcept
{
    std::unique_lock lock(mutex_);
    if (closing_) {
        return;
    }
    closing_ = true;
    if (!sink_) {
        return;
    }
    for (const auto &[operationId, operation] : operations_) {
        sink_->accept(operationEnd(operationId, operation, QStringLiteral("incomplete"),
                                    NavigationPerformance::nowNs()),
                       true);
        incompleteOperations_.fetch_add(1, std::memory_order_relaxed);
    }
    const qint64 incomplete = incompleteOperations_.load(std::memory_order_relaxed);
    const qint64 duplicate = duplicateCompletions_.load(std::memory_order_relaxed);
    const qint64 callbackErrors = callbackFailures_.load(std::memory_order_relaxed);
    NavigationTraceRecord end;
    end.type = NavigationTraceRecord::Type::SessionEnd;
    end.timestampNs = relativeTime(NavigationPerformance::nowNs());
    end.sessionId = sessionId_;
    end.droppedEvents = sink_->droppedRecords();
    end.incompleteOperations = incomplete;
    end.duplicateCompletions = duplicate;
    end.queueWatermark = sink_->queueWatermark();
    end.writerErrors = sink_->writerErrors() + callbackErrors;
    sink_->accept(std::move(end), true);
    operations_.clear();
    const std::shared_ptr<NavigationTraceSink> toClose = sink_;
    lock.unlock();
    toClose->close(2000);
}

} // namespace ketupaview::ui
