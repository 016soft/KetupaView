#pragma once

#include "decoded_image_cache.h"
#include "page_decode.h"

#include <ketupaview/core/cancellation.h>

#include <QObject>
#include <QSize>
#include <QString>
#include <QThreadPool>

#include <functional>

namespace ketupaview::ui {

// Decodes the page on screen again with more pixels when it was shown
// reduced for display (DisplayDecodeTarget) and the view now needs more:
// zoomed in, a larger window, or a copy of the full image. The result
// replaces the page's decoded-cache entry.
//
// One request runs at a time: a newer one, or cancel() when another page is
// requested, stops the previous decode early; its callback still runs, with
// no image.
class SharperImageLoader final {
public:
    using Callback = std::function<void(ImageDecodeResult)>;

    SharperImageLoader(QObject *context, QThreadPool &pool, DecodedImageCache &cache,
                       ketupaview::CancellationFlag shutdown);

    void setOperations(PageDecodeOperations operations);
    // `target` is what the view needs; an empty size asks for the full image.
    void request(const ImageReference &source, const QString &cacheKey, bool autoOrientation,
                 std::int64_t archiveLimitBytes, const DisplayDecodeTarget &target,
                 Callback callback);
    void cancel() noexcept;
    [[nodiscard]] int pendingCount() const noexcept;

private:
    QObject *context_ = nullptr;
    QThreadPool &pool_;
    DecodedImageCache &cache_;
    ketupaview::CancellationFlag shutdown_;
    PageDecodeOperations operations_;
    ketupaview::CancellationFlag current_;
    int pending_ = 0;
};

} // namespace ketupaview::ui
