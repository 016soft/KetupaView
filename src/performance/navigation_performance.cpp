#include "navigation_performance.h"

#include <QLoggingCategory>
#include <QCoreApplication>
#include <QMutexLocker>
#include <QThread>

#include <algorithm>
#include <array>
#include <chrono>
#include <utility>
#include <vector>

Q_LOGGING_CATEGORY(ketupaviewPerformanceLog, "ketupaview.perf")

namespace ketupaview::ui {
namespace {

struct PerformanceState final {
    std::atomic<NavigationOperationId> nextOperationId{1};
    std::atomic<quint64> nextSubscriptionId{1};
    std::atomic<bool> observerEnabled{false};
    QMutex mutex;
    NavigationPerformance::Observer observer;
    std::map<quint64, NavigationPerformance::Observer> subscriptions;
};

PerformanceState &state()
{
    static PerformanceState value;
    return value;
}

NavigationOperationId &threadOperation()
{
    thread_local NavigationOperationId operationId = 0;
    return operationId;
}

NavigationPerfThread &threadCategory()
{
    thread_local NavigationPerfThread category = NavigationPerfThread::Auto;
    return category;
}

const char *stageName(NavigationPerfStage stage) noexcept
{
    switch (stage) {
    case NavigationPerfStage::OperationStart: return "operation_start";
    case NavigationPerfStage::CollectionIntent: return "collection_intent";
    case NavigationPerfStage::SourceOpen: return "source_open";
    case NavigationPerfStage::ImageRequestStart: return "image_request_start";
    case NavigationPerfStage::CatalogEnumeration: return "catalog_enumeration";
    case NavigationPerfStage::CatalogReuse: return "catalog_reuse";
    case NavigationPerfStage::CandidateArchiveListing: return "candidate_archive_listing";
    case NavigationPerfStage::CandidateFolderListing: return "candidate_folder_listing";
    case NavigationPerfStage::FolderImageEnumeration: return "folder_image_enumeration";
    case NavigationPerfStage::CollectionFingerprint: return "collection_fingerprint";
    case NavigationPerfStage::ListingCacheLookup: return "listing_cache_lookup";
    case NavigationPerfStage::ListingCacheHit: return "listing_cache_hit";
    case NavigationPerfStage::ListingCacheMiss: return "listing_cache_miss";
    case NavigationPerfStage::ArchiveList: return "archive_list";
    case NavigationPerfStage::ArchiveReaderOpen: return "archive_reader_open";
    case NavigationPerfStage::ArchiveMemberRead: return "archive_member_read";
    case NavigationPerfStage::ArchiveMemberBytes: return "archive_member_bytes";
    case NavigationPerfStage::ArchiveDataReadCalls: return "archive_data_read_calls";
    case NavigationPerfStage::ArchiveDataSkipCalls: return "archive_data_skip_calls";
    case NavigationPerfStage::ImageCacheLookup: return "image_cache_lookup";
    case NavigationPerfStage::ImageCacheHit: return "image_cache_hit";
    case NavigationPerfStage::ImageCacheMiss: return "image_cache_miss";
    case NavigationPerfStage::ScaledImageCacheHit: return "scaled_image_cache_hit";
    case NavigationPerfStage::ScaledImageCacheMiss: return "scaled_image_cache_miss";
    case NavigationPerfStage::ScaledImageScale: return "scaled_image_scale";
    case NavigationPerfStage::ImageDecode: return "image_decode";
    case NavigationPerfStage::ImageReady: return "image_ready";
    case NavigationPerfStage::CanvasImageSet: return "canvas_image_set";
    case NavigationPerfStage::CanvasPaint: return "canvas_paint";
    case NavigationPerfStage::FirstPaint: return "first_paint";
    case NavigationPerfStage::WorkerQueueWait: return "worker_queue_wait";
    case NavigationPerfStage::PrefetchQueued: return "prefetch_queued";
    case NavigationPerfStage::PrefetchFinished: return "prefetch_finished";
    case NavigationPerfStage::CommandReceived: return "command_received";
    case NavigationPerfStage::NavigationState: return "navigation_state";
    case NavigationPerfStage::GuiSourceRevision: return "gui_source_revision";
    case NavigationPerfStage::PrefetchSkippedBusy: return "prefetch_skipped_busy";
    case NavigationPerfStage::PrefetchSkippedCached: return "prefetch_skipped_cached";
    case NavigationPerfStage::PrefetchSkippedLimit: return "prefetch_skipped_limit";
    case NavigationPerfStage::PrefetchSkippedAnimated: return "prefetch_skipped_animated";
    case NavigationPerfStage::ArchiveHeaderScan: return "archive_header_scan";
    case NavigationPerfStage::ArchiveMemberExtract: return "archive_member_extract";
    case NavigationPerfStage::LinuxQFileRead: return "linux_qfile_read";
    case NavigationPerfStage::LinuxQFileReadBytes: return "linux_qfile_read_bytes";
    case NavigationPerfStage::LinuxQFileReadMaxWait: return "linux_qfile_read_max_wait";
    case NavigationPerfStage::LinuxQFileSeek: return "linux_qfile_seek";
    case NavigationPerfStage::LinuxQFileSkip: return "linux_qfile_skip";
    case NavigationPerfStage::LinuxQFileSeekMaxWait: return "linux_qfile_seek_max_wait";
    case NavigationPerfStage::PrefetchRevision: return "prefetch_revision";
    case NavigationPerfStage::ImageCacheStale: return "image_cache_stale";
    case NavigationPerfStage::CandidateSelected: return "candidate_selected";
    case NavigationPerfStage::CandidateSkipped: return "candidate_skipped";
    case NavigationPerfStage::OperationCompleted: return "operation_completed";
    case NavigationPerfStage::GuiEventLoopGap: return "gui_event_loop_gap";
    case NavigationPerfStage::CollectionFormat: return "collection_format";
    case NavigationPerfStage::PrefetchCancelled: return "prefetch_cancelled";
    case NavigationPerfStage::LateStaleCallback: return "late_stale_callback";
    case NavigationPerfStage::WorkerSourceRevision: return "worker_source_revision";
    case NavigationPerfStage::PrefetchWorkerRevision: return "prefetch_worker_revision";
    case NavigationPerfStage::PrefetchDecode: return "prefetch_decode";
    case NavigationPerfStage::ImagePixelWidth: return "image_pixel_width";
    case NavigationPerfStage::ImagePixelHeight: return "image_pixel_height";
    case NavigationPerfStage::CanvasViewportWidth: return "canvas_viewport_width";
    case NavigationPerfStage::CanvasViewportHeight: return "canvas_viewport_height";
    case NavigationPerfStage::ArchiveTotalBytes: return "archive_total_bytes";
    case NavigationPerfStage::ArchiveMemberDeclaredBytes: return "archive_member_declared_bytes";
    case NavigationPerfStage::ZipMemberBackend: return "zip_member_backend";
    case NavigationPerfStage::ZipMemberFallback: return "zip_member_fallback";
    case NavigationPerfStage::ZipIndexOpen: return "zip_index_open";
    case NavigationPerfStage::ZipMemberLookup: return "zip_member_lookup";
    case NavigationPerfStage::ZipMemberDataRead: return "zip_member_data_read";
    case NavigationPerfStage::ZipMemberReadBytes: return "zip_member_read_bytes";
    case NavigationPerfStage::ZipMemberReadCalls: return "zip_member_read_calls";
    case NavigationPerfStage::ImageFormat: return "image_format";
    case NavigationPerfStage::ImageEncodedBytes: return "image_encoded_bytes";
    case NavigationPerfStage::ImageDecodedWidth: return "image_decoded_width";
    case NavigationPerfStage::ImageDecodedHeight: return "image_decoded_height";
    case NavigationPerfStage::DisplayedImageFormat: return "displayed_image_format";
    case NavigationPerfStage::DisplayedContainerFormat: return "displayed_container_format";
    case NavigationPerfStage::ImageSourceWidth: return "image_source_width";
    case NavigationPerfStage::ImageSourceHeight: return "image_source_height";
    case NavigationPerfStage::ImageDecodeCancelled: return "image_decode_cancelled";
    case NavigationPerfStage::StorageRead: return "storage_read";
    case NavigationPerfStage::StorageReadSource: return "storage_read_source";
    case NavigationPerfStage::ZipMemberCompression: return "zip_member_compression";
    case NavigationPerfStage::FullResolutionDecode: return "full_resolution_decode";
    case NavigationPerfStage::PrefetchWindowPages: return "prefetch_window_pages";
    case NavigationPerfStage::PrefetchWindowBytes: return "prefetch_window_bytes";
    case NavigationPerfStage::PrefetchOutsideWindowCancelled:
        return "prefetch_outside_window_cancelled";
    case NavigationPerfStage::PageStepDeferred: return "page_step_deferred";
    case NavigationPerfStage::PageStepSettled: return "page_step_settled";
    case NavigationPerfStage::PageStepInterval: return "page_step_interval";
    }
    return "unknown";
}

bool environmentTracingEnabled() noexcept
{
    static const bool enabled = qEnvironmentVariableIntValue("KETUPAVIEW_PERF_TRACE") == 1;
    return enabled;
}

void dispatchEvent(const NavigationPerfEvent &event)
{
    constexpr std::size_t InlineObserverCount = 8;
    std::array<NavigationPerformance::Observer, InlineObserverCount> inlineObservers;
    std::size_t inlineCount = 0;
    std::vector<NavigationPerformance::Observer> overflowObservers;
    {
        QMutexLocker lock(&state().mutex);
        const std::size_t total = (state().observer ? 1U : 0U) + state().subscriptions.size();
        if (total > inlineObservers.size()) {
            overflowObservers.reserve(total);
            if (state().observer) {
                overflowObservers.push_back(state().observer);
            }
            for (const auto &[id, observer] : state().subscriptions) {
                Q_UNUSED(id)
                overflowObservers.push_back(observer);
            }
        } else {
            if (state().observer) {
                inlineObservers[inlineCount++] = state().observer;
            }
            for (const auto &[id, observer] : state().subscriptions) {
                Q_UNUSED(id)
                inlineObservers[inlineCount++] = observer;
            }
        }
    }
    for (std::size_t index = 0; index < inlineCount; ++index) {
        inlineObservers[index](event);
    }
    for (const auto &observer : overflowObservers) {
        observer(event);
    }
    if (environmentTracingEnabled()) {
        qCInfo(ketupaviewPerformanceLog).noquote()
            << "op=" << event.operationId << "stage=" << stageName(event.stage)
            << "ts_ns=" << event.timestampNs << "duration_ns=" << event.durationNs
            << "amount=" << event.amount << "flag=" << (event.flag ? 1 : 0);
    }
}

quint32 currentThreadIndex() noexcept
{
    static std::atomic<quint32> nextIndex{1};
    thread_local const quint32 index = nextIndex.fetch_add(1, std::memory_order_relaxed);
    return index;
}

} // namespace

const char *navigationPerfStageName(NavigationPerfStage stage) noexcept
{
    return stageName(stage);
}

const char *navigationPerfThreadName(NavigationPerfThread thread) noexcept
{
    switch (thread) {
    case NavigationPerfThread::Auto: return "other";
    case NavigationPerfThread::Gui: return "gui";
    case NavigationPerfThread::ImageWorker: return "image-worker";
    case NavigationPerfThread::ArchiveWorker: return "archive-worker";
    case NavigationPerfThread::FolderWorker: return "folder-worker";
    case NavigationPerfThread::PrefetchWorker: return "prefetch-worker";
    case NavigationPerfThread::Other: return "other";
    }
    return "other";
}

bool NavigationPerformance::enabled() noexcept
{
    return environmentTracingEnabled() || state().observerEnabled.load(std::memory_order_acquire);
}

qint64 NavigationPerformance::nowNs() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

NavigationOperationId NavigationPerformance::beginOperation(bool emitStartEvent)
{
    if (!enabled()) {
        return 0;
    }
    const NavigationOperationId id =
        state().nextOperationId.fetch_add(1, std::memory_order_relaxed);
    if (emitStartEvent) {
        instant(id, NavigationPerfStage::OperationStart);
    }
    return id;
}

NavigationOperationId NavigationPerformance::currentOperation() noexcept
{
    return threadOperation();
}

void NavigationPerformance::record(NavigationOperationId operationId,
                                   NavigationPerfStage stage, qint64 startNs,
                                   qint64 amount, bool flag)
{
    const qint64 timestamp = enabled() ? nowNs() : 0;
    const qint64 elapsed = startNs > 0 && timestamp > 0
                               ? std::max<qint64>(0, timestamp - startNs)
                               : 0;
    duration(operationId, stage, elapsed, amount, flag);
}

void NavigationPerformance::duration(NavigationOperationId operationId,
                                     NavigationPerfStage stage, qint64 durationNs,
                                     qint64 amount, bool flag)
{
    if (!enabled()) {
        return;
    }
    if (operationId == 0) {
        operationId = currentOperation();
    }
    NavigationPerfThread category = threadCategory();
    if (category == NavigationPerfThread::Auto) {
        QCoreApplication *application = QCoreApplication::instance();
        category = application != nullptr && QThread::currentThread() == application->thread()
                       ? NavigationPerfThread::Gui
                       : NavigationPerfThread::Other;
    }
    const NavigationPerfEvent event{operationId, stage, nowNs(),
                                    std::max<qint64>(0, durationNs), amount, flag,
                                    category, currentThreadIndex()};
    dispatchEvent(event);
}

void NavigationPerformance::globalDuration(NavigationPerfStage stage, qint64 durationNs,
                                           qint64 amount, bool flag)
{
    if (!enabled()) {
        return;
    }
    const NavigationPerfEvent event{0, stage, nowNs(), std::max<qint64>(0, durationNs),
                                    amount, flag, NavigationPerfThread::Gui,
                                    currentThreadIndex()};
    dispatchEvent(event);
}

void NavigationPerformance::instant(NavigationOperationId operationId,
                                    NavigationPerfStage stage, qint64 amount, bool flag)
{
    record(operationId, stage, 0, amount, flag);
}

void NavigationPerformance::setObserver(Observer observer)
{
    {
        QMutexLocker lock(&state().mutex);
        state().observer = std::move(observer);
        state().observerEnabled.store(static_cast<bool>(state().observer) ||
                                          !state().subscriptions.empty(),
                                      std::memory_order_release);
    }
}

void NavigationPerformance::clearObserver()
{
    QMutexLocker lock(&state().mutex);
    state().observer = {};
    state().observerEnabled.store(!state().subscriptions.empty(), std::memory_order_release);
}

quint64 NavigationPerformance::subscribeObserver(Observer observer)
{
    if (!observer) {
        return 0;
    }
    const quint64 id = state().nextSubscriptionId.fetch_add(1, std::memory_order_relaxed);
    QMutexLocker lock(&state().mutex);
    state().subscriptions.emplace(id, std::move(observer));
    state().observerEnabled.store(true, std::memory_order_release);
    return id;
}

void NavigationPerformance::unsubscribeObserver(quint64 subscriptionId)
{
    if (subscriptionId == 0) {
        return;
    }
    QMutexLocker lock(&state().mutex);
    state().subscriptions.erase(subscriptionId);
    state().observerEnabled.store(static_cast<bool>(state().observer) ||
                                      !state().subscriptions.empty(),
                                  std::memory_order_release);
}

NavigationPerformance::OperationScope::OperationScope(
    NavigationOperationId operationId, NavigationPerfThread thread) noexcept
    : previous_(threadOperation())
    , previousThread_(threadCategory())
{
    if (operationId != 0) {
        threadOperation() = operationId;
    }
    if (thread != NavigationPerfThread::Auto) {
        threadCategory() = thread;
    }
}

NavigationPerformance::OperationScope::~OperationScope()
{
    threadOperation() = previous_;
    threadCategory() = previousThread_;
}

} // namespace ketupaview::ui
