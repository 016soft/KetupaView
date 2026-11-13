#include "navigation_trace_writer.h"

#include "image_trace.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <utility>

namespace ketupaview::ui {
namespace {

constexpr std::size_t MaxQueuedRecords = 8192;
constexpr std::size_t MaxBatchRecords = 256;

// Null for the -1 "not measured" marker of nanosecond, byte or pixel values.
QJsonValue optionalNanoseconds(qint64 value)
{
    return value < 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(value);
}

QJsonObject encode(const NavigationTraceRecord &record)
{
    QJsonObject object;
    object.insert(QStringLiteral("schema"), 1);
    object.insert(QStringLiteral("session"), record.sessionId);
    switch (record.type) {
    case NavigationTraceRecord::Type::SessionStart:
        object.insert(QStringLiteral("record"), QStringLiteral("session_start"));
        object.insert(QStringLiteral("monotonic_unit"), QStringLiteral("ns"));
        object.insert(QStringLiteral("build"), record.build);
        object.insert(QStringLiteral("qt"), QString::fromLatin1(qVersion()));
        object.insert(QStringLiteral("os"), record.platform);
        object.insert(QStringLiteral("trace_mode"),
                      record.kind.isEmpty() ? QStringLiteral("manual") : record.kind);
        object.insert(QStringLiteral("scenario"), record.scenario);
        object.insert(QStringLiteral("native_presentation"), QStringLiteral("unmeasured"));
        object.insert(QStringLiteral("storage_cache_state"), QStringLiteral("unknown"));
#if defined(Q_OS_WIN)
        object.insert(QStringLiteral("linux_qfile_io"), QStringLiteral("unsupported"));
#elif defined(Q_OS_LINUX)
        object.insert(QStringLiteral("linux_qfile_io"), QStringLiteral("aggregated"));
#else
        object.insert(QStringLiteral("linux_qfile_io"), QStringLiteral("not_applicable"));
#endif
        break;
    case NavigationTraceRecord::Type::Event:
        object.insert(QStringLiteral("record"), QStringLiteral("event"));
        object.insert(QStringLiteral("op"), static_cast<qint64>(record.operationId));
        object.insert(QStringLiteral("t_ns"), record.timestampNs);
        object.insert(QStringLiteral("stage"),
                      QString::fromLatin1(navigationPerfStageName(record.stage)));
        object.insert(QStringLiteral("thread"),
                      QString::fromLatin1(navigationPerfThreadName(record.thread)));
        object.insert(QStringLiteral("duration_ns"), record.durationNs);
        object.insert(QStringLiteral("amount"), record.amount);
        object.insert(QStringLiteral("flag"), record.flag);
        if (!record.kind.isEmpty()) {
            object.insert(QStringLiteral("kind"), record.kind);
        }
        if (!record.input.isEmpty()) {
            object.insert(QStringLiteral("input"), record.input);
        }
        if (!record.outcome.isEmpty()) {
            object.insert(QStringLiteral("outcome"), record.outcome);
        }
        if (!record.direction.isEmpty()) {
            object.insert(QStringLiteral("direction"), record.direction);
        }
        if (!record.collectionFormat.isEmpty()) {
            object.insert(QStringLiteral("collection_format"), record.collectionFormat);
        }
        break;
    case NavigationTraceRecord::Type::OperationEnd:
        object.insert(QStringLiteral("record"), QStringLiteral("operation_end"));
        object.insert(QStringLiteral("op"), static_cast<qint64>(record.operationId));
        object.insert(QStringLiteral("t_ns"), record.timestampNs);
        object.insert(QStringLiteral("kind"), record.kind);
        object.insert(QStringLiteral("input"), record.input);
        object.insert(QStringLiteral("outcome"), record.outcome);
        object.insert(QStringLiteral("operation_age_ns"),
                      optionalNanoseconds(record.operationAgeNs));
        object.insert(QStringLiteral("direction"), record.direction);
        object.insert(QStringLiteral("collection_format"), record.collectionFormat);
        object.insert(QStringLiteral("image_cache_hit"), record.imageCacheHit);
        object.insert(QStringLiteral("listing_cache_hit"), record.listingCacheHit);
        object.insert(QStringLiteral("image_cache_miss"), record.imageCacheMiss);
        object.insert(QStringLiteral("listing_cache_miss"), record.listingCacheMiss);
        object.insert(QStringLiteral("in_process_cache_state"), record.inProcessCacheState);
        object.insert(QStringLiteral("command_to_image_set_ns"),
                      optionalNanoseconds(record.commandToImageSetNs));
        object.insert(QStringLiteral("command_to_first_qt_paint_ns"),
                      optionalNanoseconds(record.commandToFirstPaintNs));
        object.insert(QStringLiteral("image_set_to_first_qt_paint_ns"),
                      optionalNanoseconds(record.imageSetToFirstPaintNs));
        object.insert(QStringLiteral("native_presentation"), QStringLiteral("unmeasured"));
        object.insert(QStringLiteral("archive_bytes"), optionalNanoseconds(record.archiveBytes));
        object.insert(QStringLiteral("container_format"),
                      record.containerFormat.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                       : QJsonValue(record.containerFormat));
        object.insert(QStringLiteral("image_format"),
                      record.imageFormat < 0 ? QJsonValue(QJsonValue::Null)
                                             : QJsonValue(imageFormatTraceName(record.imageFormat)));
        object.insert(QStringLiteral("image_width"), optionalNanoseconds(record.imageWidth));
        object.insert(QStringLiteral("image_height"), optionalNanoseconds(record.imageHeight));
        break;
    case NavigationTraceRecord::Type::Context:
        object.insert(QStringLiteral("record"), QStringLiteral("run_context"));
        object.insert(QStringLiteral("t_ns"), record.timestampNs);
        object.insert(QStringLiteral("auto_orientation"), record.autoOrientation);
        object.insert(QStringLiteral("scaling_mode"), record.scalingMode);
        object.insert(QStringLiteral("decoded_image_cache_enabled"), record.imageCacheEnabled);
        object.insert(QStringLiteral("scaled_image_cache_enabled"),
                      record.scaledImageCacheEnabled);
        object.insert(QStringLiteral("archive_entry_limit_bytes"),
                      static_cast<qint64>(record.archiveEntryLimitBytes));
        object.insert(QStringLiteral("decoded_cache_cost_kib"), record.decodedCacheCostKiB);
        object.insert(QStringLiteral("scaled_cache_cost_kib"), record.scaledCacheCostKiB);
        object.insert(QStringLiteral("decoded_cache_budget_kib"), record.decodedCacheBudgetKiB);
        object.insert(QStringLiteral("scaled_cache_budget_kib"), record.scaledCacheBudgetKiB);
        object.insert(QStringLiteral("reduced_decoding"), record.reducedDecoding);
        object.insert(QStringLiteral("prefetch_pages_ahead"), record.prefetchPagesAhead);
        object.insert(QStringLiteral("prefetch_threads"), record.prefetchThreads);
        object.insert(QStringLiteral("prefetch_memory_percent"), record.prefetchMemoryPercent);
        object.insert(QStringLiteral("storage_cache_state"), QStringLiteral("unknown"));
        break;
    case NavigationTraceRecord::Type::SessionEnd:
        object.insert(QStringLiteral("record"), QStringLiteral("session_end"));
        object.insert(QStringLiteral("t_ns"), record.timestampNs);
        object.insert(QStringLiteral("dropped_events"), record.droppedEvents);
        object.insert(QStringLiteral("incomplete_operations"), record.incompleteOperations);
        object.insert(QStringLiteral("duplicate_completions"), record.duplicateCompletions);
        object.insert(QStringLiteral("queue_watermark"), record.queueWatermark);
        object.insert(QStringLiteral("writer_errors"), record.writerErrors);
        break;
    }
    return object;
}

} // namespace

struct NavigationTraceWriter::State final {
    struct Queued final {
        NavigationTraceRecord record;
        bool critical = false;
    };

    mutable std::mutex mutex;
    std::condition_variable available;
    std::condition_variable finishedCondition;
    std::deque<Queued> queue;
    std::atomic<qint64> dropped{0};
    std::atomic<qint64> watermark{0};
    std::atomic<qint64> errors{0};
    bool stopping = false;
    bool finished = false;
    bool writeFailed = false;
};

NavigationTraceWriter::NavigationTraceWriter(const QString &absolutePath,
                                             QString *errorMessage)
    : state_(std::make_shared<State>())
{
    auto opened = std::make_shared<std::promise<bool>>();
    std::future<bool> openResult = opened->get_future();
    const auto state = state_;
    worker_ = std::thread([state, absolutePath, opened] {
        QFile file(absolutePath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            opened->set_value(false);
            std::lock_guard lock(state->mutex);
            state->finished = true;
            state->finishedCondition.notify_all();
            return;
        }
        opened->set_value(true);
        for (;;) {
            std::deque<State::Queued> batch;
            {
                std::unique_lock lock(state->mutex);
                state->available.wait_for(lock, std::chrono::milliseconds(100), [&] {
                    return state->stopping || !state->queue.empty();
                });
                const std::size_t amount = std::min(MaxBatchRecords, state->queue.size());
                for (std::size_t i = 0; i < amount; ++i) {
                    batch.push_back(std::move(state->queue.front()));
                    state->queue.pop_front();
                }
                if (state->stopping && batch.empty() && state->queue.empty()) {
                    break;
                }
            }
            for (const State::Queued &queued : batch) {
                if (state->writeFailed) {
                    continue;
                }
                QByteArray line = QJsonDocument(encode(queued.record))
                                      .toJson(QJsonDocument::Compact);
                line.append('\n');
                qsizetype written = 0;
                while (written < line.size()) {
                    const qint64 result = file.write(line.constData() + written,
                                                     line.size() - written);
                    if (result <= 0) {
                        state->errors.fetch_add(1, std::memory_order_relaxed);
                        state->writeFailed = true;
                        break;
                    }
                    written += static_cast<qsizetype>(result);
                }
            }
            if (!batch.empty() && !state->writeFailed && !file.flush()) {
                state->errors.fetch_add(1, std::memory_order_relaxed);
                state->writeFailed = true;
            }
        }
        if (!state->writeFailed && !file.flush()) {
            state->errors.fetch_add(1, std::memory_order_relaxed);
        }
        file.close();
        {
            std::lock_guard lock(state->mutex);
            state->finished = true;
        }
        state->finishedCondition.notify_all();
    });

    if (openResult.wait_for(std::chrono::seconds(5)) == std::future_status::ready) {
        open_ = openResult.get();
        if (!open_) {
            if (errorMessage != nullptr) {
                *errorMessage = QCoreApplication::translate(
                    "NavigationTraceWriter",
                    "Could not create the selected log file (it may already exist or the folder may not be writable).");
            }
            if (worker_.joinable()) {
                worker_.join();
            }
        }
    } else {
        if (errorMessage != nullptr) {
            *errorMessage = QCoreApplication::translate(
                "NavigationTraceWriter", "Timed out opening the selected log file.");
        }
        {
            std::lock_guard lock(state_->mutex);
            state_->stopping = true;
        }
        state_->available.notify_one();
        if (worker_.joinable()) {
            worker_.detach();
        }
    }
}

NavigationTraceWriter::~NavigationTraceWriter()
{
    close(2000);
}

bool NavigationTraceWriter::isOpen() const noexcept
{
    return open_;
}

void NavigationTraceWriter::accept(NavigationTraceRecord record, bool critical) noexcept
{
    if (!open_ || !state_) {
        return;
    }
    try {
        // The writer releases this short queue lock before serializing or doing
        // any file I/O. Keep producer events instead of treating transient
        // mutex contention as queue pressure; actual overflow is still bounded
        // and counted below.
        std::lock_guard lock(state_->mutex);
        if (state_->stopping) {
            state_->dropped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (state_->queue.size() >= MaxQueuedRecords) {
            if (critical) {
                const auto evict = std::find_if(state_->queue.begin(), state_->queue.end(),
                                                [](const State::Queued &item) {
                                                    return !item.critical;
                                                });
                if (evict != state_->queue.end()) {
                    state_->queue.erase(evict);
                    state_->dropped.fetch_add(1, std::memory_order_relaxed);
                } else if (record.type == NavigationTraceRecord::Type::SessionEnd) {
                    state_->queue.pop_front();
                    state_->dropped.fetch_add(1, std::memory_order_relaxed);
                    record.droppedEvents += 1;
                } else {
                    state_->dropped.fetch_add(1, std::memory_order_relaxed);
                    return;
                }
            } else {
                state_->dropped.fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
        state_->queue.push_back({std::move(record), critical});
        const qint64 size = static_cast<qint64>(state_->queue.size());
        qint64 watermark = state_->watermark.load(std::memory_order_relaxed);
        while (size > watermark && !state_->watermark.compare_exchange_weak(
                                        watermark, size, std::memory_order_relaxed)) {
        }
        state_->available.notify_one();
    } catch (...) {
        state_->dropped.fetch_add(1, std::memory_order_relaxed);
    }
}

void NavigationTraceWriter::close(qint64 timeoutMilliseconds) noexcept
{
    if (!state_ || !worker_.joinable()) {
        return;
    }
    {
        std::lock_guard lock(state_->mutex);
        state_->stopping = true;
    }
    state_->available.notify_one();
    bool finished = false;
    {
        std::unique_lock lock(state_->mutex);
        finished = state_->finishedCondition.wait_for(
            lock, std::chrono::milliseconds(std::max<qint64>(0, timeoutMilliseconds)),
            [&] { return state_->finished; });
    }
    if (finished) {
        worker_.join();
    } else {
        worker_.detach();
    }
    open_ = false;
}

qint64 NavigationTraceWriter::droppedRecords() const noexcept
{
    return state_ ? state_->dropped.load(std::memory_order_relaxed) : 0;
}

qint64 NavigationTraceWriter::queueWatermark() const noexcept
{
    return state_ ? state_->watermark.load(std::memory_order_relaxed) : 0;
}

qint64 NavigationTraceWriter::writerErrors() const noexcept
{
    return state_ ? state_->errors.load(std::memory_order_relaxed) : 0;
}

} // namespace ketupaview::ui
