#include "page_decode.h"

#include "../performance/image_trace.h"

#include <QCoreApplication>

namespace ketupaview::ui {
namespace {

ImageReference withRevision(ImageReference source, const CollectionRevision &revision)
{
    if (revision.valid) {
        source.sourceSizeBytes = revision.sizeBytes;
        source.sourceModifiedTimeMs = revision.modifiedTimeMs;
    }
    return source;
}

CollectionRevision tracedRevision(const PageDecodeRequest &request,
                                  const PageDecodeOperations &operations, bool trace)
{
    const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
    const CollectionRevision revision = imageSourceRevision(request.source, operations.revision);
    if (trace) {
        NavigationPerformance::record(request.operationId,
                                      NavigationPerfStage::WorkerSourceRevision, started,
                                      revision.valid ? 1 : 0, revision.valid);
    }
    return revision;
}

} // namespace

ImageDecodeResult decodePageAtRevision(const PageDecodeRequest &request,
                                       const PageDecodeOperations &operations,
                                       const std::function<bool()> &stillWanted)
{
    const bool trace = NavigationPerformance::enabled();
    ImageDecodeResult result;
    // The revision the pixels belong to, taken before reading them; the
    // decoder also checks archive members against it.
    const CollectionRevision revision = tracedRevision(request, operations, trace);
    const ImageReference revisedSource = withRevision(request.source, revision);
    const qint64 decodeStarted = trace ? NavigationPerformance::nowNs() : 0;
    if (stillWanted()) {
        result = request.video
            ? operations.loadVideo(revisedSource, request.archiveLimitBytes)
            : operations.decode(revisedSource, request.autoOrientation,
                                request.archiveLimitBytes, request.display);
    }
    if (trace) {
        traceDecodedImage(request.operationId, decodedImageFacts(result, request.source));
        NavigationPerformance::record(request.operationId, request.decodeStage, decodeStarted,
                                      result.image.sizeInBytes(), !result.image.isNull());
    }
    if (!result.image.isNull() && revision.valid) {
        const CollectionRevision after = tracedRevision(request, operations, trace);
        if (after != revision) {
            result.image = {};
            result.animationData.clear();
            result.videoData.clear();
            result.videoFile.reset();
            result.error = QCoreApplication::translate("ImageLoadingController",
                                                       "Image source changed while loading");
            if (trace) {
                NavigationPerformance::instant(request.operationId,
                                               NavigationPerfStage::ImageCacheStale);
            }
        }
    }
    result.sourceRevision = revision;
    if (trace) {
        result.workerCompletedAtNs = NavigationPerformance::nowNs();
    }
    return result;
}

} // namespace ketupaview::ui
