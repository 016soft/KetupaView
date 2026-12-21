#include "image_loading_operations.h"
#include "video_page_loading.h"

#include <QCoreApplication>
#include <QThread>

#include <atomic>
#include <utility>

namespace ketupaview::ui {
namespace {

void reportGuiThreadFileOperation(const char *operation)
{
    qFatal("KetupaView file operation '%s' ran on the GUI thread", operation);
}

std::atomic<WorkerThreadViolationHandler> workerThreadViolationHandler{
    reportGuiThreadFileOperation};

#ifdef KETUPAVIEW_CHECK_WORKER_THREAD_IO
template <typename Function>
void addWorkerThreadCheck(Function &function, const char *name)
{
    if (!function) {
        return;
    }
    function = [inner = std::move(function), name](auto &&...arguments) {
        const QCoreApplication *application = QCoreApplication::instance();
        if (application != nullptr && QThread::currentThread() == application->thread()) {
            workerThreadViolationHandler.load()(name);
        }
        return inner(std::forward<decltype(arguments)>(arguments)...);
    };
}
#endif

} // namespace

bool workerThreadChecksEnabled() noexcept
{
#ifdef KETUPAVIEW_CHECK_WORKER_THREAD_IO
    return true;
#else
    return false;
#endif
}

WorkerThreadViolationHandler setWorkerThreadViolationHandler(
    WorkerThreadViolationHandler handler) noexcept
{
    return workerThreadViolationHandler.exchange(handler != nullptr
                                                     ? handler
                                                     : reportGuiThreadFileOperation);
}

ImageLoadingFileOperations withWorkerThreadChecks(ImageLoadingFileOperations operations)
{
#ifdef KETUPAVIEW_CHECK_WORKER_THREAD_IO
    addWorkerThreadCheck(operations.collectionDiscovery.enumerateDirectory,
                         "enumerateDirectory");
    addWorkerThreadCheck(operations.listFolder, "listFolder");
    addWorkerThreadCheck(operations.listArchive, "listArchive");
    addWorkerThreadCheck(operations.getRevision, "getRevision");
    addWorkerThreadCheck(operations.decode, "decode");
    addWorkerThreadCheck(operations.decodeForDisplay, "decodeForDisplay");
    addWorkerThreadCheck(operations.loadVideo, "loadVideo");
    addWorkerThreadCheck(operations.inspectOpenTarget, "inspectOpenTarget");
#endif
    return operations;
}

// Fills in the production file operations; tests inject their own.
ImageLoadingFileOperations withDefaultOperations(ImageLoadingFileOperations operations)
{
    if (!operations.listFolder) {
        operations.listFolder = folderImages;
    }
    if (!operations.listArchive) {
        operations.listArchive = ketupaview::archive::listImages;
    }
    if (!operations.getRevision) {
        operations.getRevision = collectionRevision;
    }
    if (!operations.decodeForDisplay) {
        if (operations.decode) {
            operations.decodeForDisplay = [decode = operations.decode](
                                              const ImageReference &source, bool autoOrientation,
                                              std::int64_t archiveLimit,
                                              const DisplayDecodeTarget &) {
                return decode(source, autoOrientation, archiveLimit);
            };
        } else {
            operations.decodeForDisplay = decodeImage;
        }
    }
    if (!operations.decode) {
        operations.decode = [](const ImageReference &source, bool autoOrientation,
                               std::int64_t archiveLimit) {
            return decodeImage(source, autoOrientation, archiveLimit);
        };
    }
    if (!operations.loadVideo) {
        operations.loadVideo = [](const ImageReference &source, std::int64_t maxBytes) {
            return loadVideoPage(source, maxBytes);
        };
    }
    if (!operations.inspectOpenTarget) {
        operations.inspectOpenTarget = inspectOpenTarget;
    }
    return withWorkerThreadChecks(std::move(operations));
}

// Image sources and archives have revisions that do not depend on the page
// suffixes; the prefetcher and image requests only ask for those.
std::function<CollectionRevision(const QString &, CollectionKind)> sourceRevisionReader(
    std::function<CollectionRevision(const QString &, CollectionKind, const QStringList &)>
        getRevision)
{
    return [getRevision = std::move(getRevision)](const QString &path, CollectionKind kind) {
        return getRevision(path, kind, {});
    };
}

} // namespace ketupaview::ui
