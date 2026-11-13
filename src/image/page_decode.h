#pragma once

#include "image_decoder.h"
#include "image_source_catalog.h"
#include "../performance/navigation_performance.h"

#include <cstdint>
#include <functional>

namespace ketupaview::ui {

// One foreground decode of a page, run on a worker: what to decode and how
// its trace stages are named.
struct PageDecodeRequest final {
    ImageReference source;
    bool autoOrientation = false;
    std::int64_t archiveLimitBytes = 0;
    DisplayDecodeTarget display;
    bool video = false;
    NavigationOperationId operationId = 0;
    // ImageDecode for a page request, FullResolutionDecode for a sharper
    // decode of the page on screen.
    NavigationPerfStage decodeStage = NavigationPerfStage::ImageDecode;
};

struct PageDecodeOperations final {
    std::function<CollectionRevision(const QString &, CollectionKind)> revision;
    std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t,
                                    const DisplayDecodeTarget &)>
        decode;
    std::function<ImageDecodeResult(const ImageReference &, std::int64_t)> loadVideo;
};

// Takes the source's revision, decodes the page (or loads the video) when
// `stillWanted` allows it, and takes the revision again: pixels whose source
// changed meanwhile are dropped with an error. The result carries the
// revision the pixels belong to. Records the decode facts and spans while
// tracing.
[[nodiscard]] ImageDecodeResult decodePageAtRevision(const PageDecodeRequest &request,
                                                     const PageDecodeOperations &operations,
                                                     const std::function<bool()> &stillWanted);

} // namespace ketupaview::ui
