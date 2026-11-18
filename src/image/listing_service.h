#pragma once

#include "image_loading_operations.h"
#include "image_source_catalog.h"
#include "listing_request_queue.h"
#include "background_task.h"
#include "page_formats.h"
#include "../performance/navigation_performance.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/collection_navigator.h>

#include <QDeadlineTimer>
#include <QObject>
#include <QStringList>
#include <QThreadPool>

#include <functional>
#include <vector>

namespace ketupaview::ui {

struct FolderListingResult final {
    std::vector<ImageReference> pages;
    CollectionRevision revision;
    bool stable = true;
};

// The listing half of the loading layer: folder and archive listings (two
// workers each, with bounded request queues that merge duplicates and
// answer dropped requests), collection revisions, collection discovery and
// open targets, all with the page formats current at the request. A listing
// takes the collection revision before and after reading and reports a
// change as unstable. Every requester is answered on the GUI thread.
// ImageLoadingController owns it and forwards its public listing calls.
class ListingService final : public QObject {
public:
    using ArchiveReadyCallback = std::function<void(ketupaview::archive::ListingResult)>;
    using CollectionsReadyCallback = std::function<void(CollectionDiscoveryResult)>;
    using FolderReadyCallback = std::function<void(FolderListingResult)>;
    using RevisionReadyCallback = std::function<void(CollectionRevision)>;
    using OpenTargetCallback = std::function<void(OpenTarget)>;

    // `generalPool` (revisions, discovery, open targets) is shared with the
    // owner; `cancellation` is the owner's shutdown flag.
    ListingService(const ImageLoadingFileOperations &operations, QThreadPool &generalPool,
                   ketupaview::CancellationFlag cancellation, QObject *parent = nullptr);
    ~ListingService() override;

    void requestArchiveListing(const QString &path, ArchiveReadyCallback callback,
                               NavigationOperationId operationId,
                               CollectionRevision expectedRevision);
    void requestFolderListing(const QString &path, FolderReadyCallback callback,
                              NavigationOperationId operationId,
                              CollectionRevision expectedRevision);
    void requestCollectionRevision(const QString &path, CollectionKind kind,
                                   RevisionReadyCallback callback,
                                   NavigationOperationId operationId);
    void requestCollections(const ImageReference &source, CollectionsReadyCallback callback,
                            NavigationOperationId operationId);
    void requestOpenTarget(const QString &path, OpenTargetCallback callback);
    void cancelQueuedArchiveListings() noexcept;
    void cancelQueuedFolderListings() noexcept;

    // A value with other suffixes than the current one gets a new revision.
    void setPageFormats(PageFormats formats);
    [[nodiscard]] const PageFormats &pageFormats() const noexcept;

    [[nodiscard]] int pendingCount() const noexcept;
    // Drops queued listings and waits for running ones until the deadline.
    [[nodiscard]] bool shutdown(QDeadlineTimer deadline);

private:
    struct PendingArchiveListing final {
        QString path;
        QStringList extensions;
        std::vector<ArchiveReadyCallback> callbacks;
        NavigationOperationId operationId = 0;
        CollectionRevision expectedRevision;
        qint64 queuedAt = 0;
        bool tracing = false;
    };

    struct PendingFolderListing final {
        QString path;
        QStringList extensions;
        std::vector<FolderReadyCallback> callbacks;
        NavigationOperationId operationId = 0;
        CollectionRevision expectedRevision;
        qint64 queuedAt = 0;
        bool tracing = false;
    };

    void startArchiveListing(PendingArchiveListing request);
    void startFolderListing(PendingFolderListing request);

    ImageLoadingFileOperations operations_;
    QThreadPool &generalPool_;
    CountedBackgroundTasks tasks_;
    PageFormats pageFormats_;
    quint64 collectionGeneration_ = 0;
    QThreadPool archiveThreadPool_;
    QThreadPool folderThreadPool_;
    // Admission matches the archive/folder pool sizes set in the constructor.
    static constexpr int ListingWorkerCount = 2;
    ListingRequestQueue<PendingArchiveListing> archiveListings_{ListingWorkerCount};
    ListingRequestQueue<PendingFolderListing> folderListings_{ListingWorkerCount};
};

} // namespace ketupaview::ui
