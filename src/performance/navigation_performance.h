#pragma once

#include <QMutex>

#include <atomic>
#include <functional>
#include <map>

namespace ketupaview::ui {

using NavigationOperationId = quint64;

enum class NavigationPerfStage {
    OperationStart,
    CollectionIntent,
    SourceOpen,
    ImageRequestStart,
    CatalogEnumeration,
    CatalogReuse,
    CandidateArchiveListing,
    CandidateFolderListing,
    FolderImageEnumeration,
    CollectionFingerprint,
    ListingCacheLookup,
    ListingCacheHit,
    ListingCacheMiss,
    ArchiveList,
    ArchiveReaderOpen,
    ArchiveMemberRead,
    ArchiveMemberBytes,
    ArchiveDataReadCalls,
    ArchiveDataSkipCalls,
    ImageCacheLookup,
    ImageCacheHit,
    ImageCacheMiss,
    ScaledImageCacheHit,
    ScaledImageCacheMiss,
    ScaledImageScale,
    ImageDecode,
    ImageReady,
    CanvasImageSet,
    CanvasPaint,
    FirstPaint,
    WorkerQueueWait,
    PrefetchQueued,
    PrefetchFinished,
    CommandReceived,
    NavigationState,
    GuiSourceRevision,
    PrefetchSkippedBusy,
    PrefetchSkippedCached,
    PrefetchSkippedLimit,
    PrefetchSkippedAnimated,
    ArchiveHeaderScan,
    ArchiveMemberExtract,
    LinuxQFileRead,
    LinuxQFileReadBytes,
    LinuxQFileReadMaxWait,
    LinuxQFileSeek,
    LinuxQFileSkip,
    LinuxQFileSeekMaxWait,
    PrefetchRevision,
    ImageCacheStale,
    CandidateSelected,
    CandidateSkipped,
    OperationCompleted,
    GuiEventLoopGap,
    CollectionFormat,
    PrefetchCancelled,
    LateStaleCallback,
    WorkerSourceRevision,
    PrefetchWorkerRevision,
    PrefetchDecode,
    ImagePixelWidth,
    ImagePixelHeight,
    CanvasViewportWidth,
    CanvasViewportHeight,
    ArchiveTotalBytes,
    ArchiveMemberDeclaredBytes,
    ZipMemberBackend,
    ZipMemberFallback,
    ZipIndexOpen,
    ZipMemberLookup,
    ZipMemberDataRead,
    ZipMemberReadBytes,
    ZipMemberReadCalls,
};

enum class NavigationPerfThread : quint8 {
    Auto,
    Gui,
    ImageWorker,
    ArchiveWorker,
    FolderWorker,
    PrefetchWorker,
    Other,
};

struct NavigationPerfEvent final {
    NavigationOperationId operationId = 0;
    NavigationPerfStage stage = NavigationPerfStage::CollectionIntent;
    qint64 timestampNs = 0;
    qint64 durationNs = 0;
    qint64 amount = 0;
    bool flag = false;
    NavigationPerfThread thread = NavigationPerfThread::Auto;
};

class NavigationPerformance final {
public:
    using Observer = std::function<void(const NavigationPerfEvent &)>;

    [[nodiscard]] static bool enabled() noexcept;
    [[nodiscard]] static qint64 nowNs() noexcept;
    [[nodiscard]] static NavigationOperationId beginOperation(bool emitStartEvent = true);
    [[nodiscard]] static NavigationOperationId currentOperation() noexcept;
    static void record(NavigationOperationId operationId, NavigationPerfStage stage,
                       qint64 startNs, qint64 amount = 0, bool flag = false);
    static void duration(NavigationOperationId operationId, NavigationPerfStage stage,
                         qint64 durationNs, qint64 amount = 0, bool flag = false);
    static void globalDuration(NavigationPerfStage stage, qint64 durationNs,
                               qint64 amount = 0, bool flag = false);
    static void instant(NavigationOperationId operationId, NavigationPerfStage stage,
                        qint64 amount = 0, bool flag = false);
    static void setObserver(Observer observer);
    static void clearObserver();
    [[nodiscard]] static quint64 subscribeObserver(Observer observer);
    static void unsubscribeObserver(quint64 subscriptionId);

    class OperationScope final {
    public:
        explicit OperationScope(
            NavigationOperationId operationId,
            NavigationPerfThread thread = NavigationPerfThread::Auto) noexcept;
        ~OperationScope();
        OperationScope(const OperationScope &) = delete;
        OperationScope &operator=(const OperationScope &) = delete;

    private:
        NavigationOperationId previous_ = 0;
        NavigationPerfThread previousThread_ = NavigationPerfThread::Auto;
    };
};

[[nodiscard]] const char *navigationPerfStageName(NavigationPerfStage stage) noexcept;
[[nodiscard]] const char *navigationPerfThreadName(NavigationPerfThread thread) noexcept;

} // namespace ketupaview::ui
