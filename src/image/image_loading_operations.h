#pragma once

#include "image_decoder.h"
#include "image_source_catalog.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_sequence.h>

#include <QString>
#include <QStringList>

#include <cstdint>
#include <functional>
#include <vector>

namespace ketupaview::ui {

// The file system work of the loading layer, run on its worker threads.
// Tests inject their own; every operation receives the page suffixes it
// needs as an argument instead of reading a global.
struct ImageLoadingFileOperations final {
    CollectionDiscoveryOperations collectionDiscovery;
    std::function<std::vector<ImageReference>(const QString &, const QStringList &)> listFolder;
    std::function<ketupaview::archive::ListingResult(const QString &, const QStringList &)>
        listArchive;
    // The page suffixes only matter for a directory's fingerprint.
    std::function<CollectionRevision(const QString &, CollectionKind, const QStringList &)>
        getRevision;
    std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t)> decode;
    // The decode the loading layer uses, which may reduce for display. When
    // only `decode` is set (tests), this calls it and ignores the target.
    std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t,
                                    const DisplayDecodeTarget &)>
        decodeForDisplay;
    std::function<ImageDecodeResult(const ImageReference &, std::int64_t)> loadVideo;
    std::function<OpenTarget(const QString &)> inspectOpenTarget;
};

// Debug builds (KETUPAVIEW_CHECK_WORKER_THREAD_IO) check that no file
// operation of the loading layer runs on the GUI thread, so a regression of
// "nothing blocks the GUI thread" fails the tests. A violation goes to the
// handler, which by default ends the process with qFatal.
using WorkerThreadViolationHandler = void (*)(const char *operation);
[[nodiscard]] bool workerThreadChecksEnabled() noexcept;
// Returns the previous handler; nullptr restores the default.
WorkerThreadViolationHandler setWorkerThreadViolationHandler(
    WorkerThreadViolationHandler handler) noexcept;
// Wraps every set operation with the check (unchanged in other builds).
[[nodiscard]] ImageLoadingFileOperations withWorkerThreadChecks(
    ImageLoadingFileOperations operations);

// Sets every operation the caller left empty to the production one, with
// the worker-thread checks of withWorkerThreadChecks.
[[nodiscard]] ImageLoadingFileOperations withDefaultOperations(
    ImageLoadingFileOperations operations);
// Image sources and archives have revisions that do not depend on the page
// suffixes; the prefetcher and image requests only ask for those.
[[nodiscard]] std::function<CollectionRevision(const QString &, CollectionKind)>
sourceRevisionReader(
    std::function<CollectionRevision(const QString &, CollectionKind, const QStringList &)>
        getRevision);

} // namespace ketupaview::ui
