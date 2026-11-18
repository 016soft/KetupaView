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
    // Facts about a decoded image, reported on the decoding worker just
    // before its ImageDecode/PrefetchDecode span (see traceDecodedImage).
    ImageFormat,
    ImageEncodedBytes,
    ImageDecodedWidth,
    ImageDecodedHeight,
    // The type (an ImageFormat code) of the image an operation displays;
    // its pixel size follows as ImagePixelWidth/Height.
    DisplayedImageFormat,
    // Where that image came from: a CollectionFormat code (0 folder, else the
    // archive type).
    DisplayedContainerFormat,
    // The full (oriented) pixel size of a decoded image when it is known;
    // it differs from ImageDecodedWidth/Height for a reduced decode.
    ImageSourceWidth,
    ImageSourceHeight,
    // A decode stopped because the page was no longer wanted.
    ImageDecodeCancelled,
    // Time spent waiting for the disk or network share while decoding one
    // image (amount: bytes read), and where it read from (amount: 0 a file,
    // 1 an archive member).
    StorageRead,
    StorageReadSource,
    // A ZIP member's compression method (amount: the ZIP method number).
    ZipMemberCompression,
    // Decoding the full resolution of an image first shown reduced.
    FullResolutionDecode,
    // Prefetch planning: pages in the window (amount) and their estimated
    // decoded bytes; jobs cancelled because the window moved away.
    PrefetchWindowPages,
    PrefetchWindowBytes,
    PrefetchOutsideWindowCancelled,
    // Fast page turning: a step whose load waits for the steps to pause,
    // and how long the step that was finally loaded waited.
    PageStepDeferred,
    PageStepSettled,
    // Time since the previous page step (a duration).
    PageStepInterval,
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
    // Small number unique to the OS thread that recorded the event, so
    // concurrent workers of the same category can be told apart.
    quint32 threadIndex = 0;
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
