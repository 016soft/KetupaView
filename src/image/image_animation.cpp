#include "image_animation.h"

#include "image_decoder.h"

#include <QBuffer>
#include <QImage>
#include <QMovie>
#include <QTimer>

#ifdef KETUPAVIEW_HAS_WEBP
#include <webp/decode.h>
#include <webp/demux.h>
#endif

#include <algorithm>
#include <utility>

int animationFrameDelayMilliseconds(int frameDurationMilliseconds) noexcept
{
    // Like web browsers, treat 0-10 ms frames (a common encoder artifact) as
    // 100 ms instead of decoding a full frame every millisecond.
    constexpr int MinimumHonouredDurationMilliseconds = 11;
    constexpr int ShortFrameDelayMilliseconds = 100;
    return frameDurationMilliseconds < MinimumHonouredDurationMilliseconds
               ? ShortFrameDelayMilliseconds
               : frameDurationMilliseconds;
}

ImageAnimationPlayer::ImageAnimationPlayer(QObject *parent)
    : QObject(parent)
{
}

ImageAnimationPlayer::~ImageAnimationPlayer()
{
    stop();
}

void ImageAnimationPlayer::setFrameHandler(std::function<void(QImage)> handler)
{
    frameHandler_ = std::move(handler);
}

bool ImageAnimationPlayer::startFromFile(const QString &filePath, const QByteArray &format)
{
    stop();
    auto *movie = new QMovie(filePath, format, this);
    if (!movie->isValid()) {
        delete movie;
        return false;
    }
    return startMovie(movie, nullptr);
}

bool ImageAnimationPlayer::startFromData(QByteArray imageData, const QByteArray &format)
{
    stop();
    auto *buffer = new QBuffer(this);
    buffer->setData(std::move(imageData));
    if (!buffer->open(QIODevice::ReadOnly)) {
        delete buffer;
        return false;
    }
    auto *movie = new QMovie(buffer, format, this);
    if (!movie->isValid()) {
        delete movie;
        delete buffer;
        return false;
    }
    return startMovie(movie, buffer);
}

bool ImageAnimationPlayer::startMovie(QMovie *movie, QBuffer *buffer)
{
    movie_ = movie;
    movieBuffer_ = buffer;
    movie_->setCacheMode(QMovie::CacheNone);
    // QMovie emits on this QObject's thread, so frame delivery remains on the canvas/UI thread.
    connect(movie_, &QMovie::frameChanged, this, [this] {
        if (movie_ != nullptr && frameHandler_) {
            frameHandler_(movie_->currentImage());
        }
    });
    movie_->start();
    if (frameHandler_) {
        frameHandler_(movie_->currentImage());
    }
    return movie_->state() != QMovie::NotRunning;
}

#ifdef KETUPAVIEW_HAS_WEBP
bool ImageAnimationPlayer::startWebP(QByteArray imageData)
{
    stop();
    // The decoder borrows this storage, so it remains a member until stop deletes the decoder.
    webpAnimationData_ = std::move(imageData);

    WebPData data;
    WebPDataInit(&data);
    data.bytes = reinterpret_cast<const uint8_t *>(webpAnimationData_.constData());
    data.size = static_cast<size_t>(webpAnimationData_.size());
    WebPAnimDecoderOptions options;
    if (!WebPAnimDecoderOptionsInit(&options)) {
        stop();
        return false;
    }
    options.color_mode = MODE_RGBA;
    // WebPAnimDecoderNew allocates canvas-sized buffers immediately, so check
    // the declared canvas against the image allocation budget first.
    WebPBitstreamFeatures features{};
    if (WebPGetFeatures(data.bytes, data.size, &features) != VP8_STATUS_OK ||
        ketupaview::ui::exceedsImageAllocationLimit(features.width, features.height)) {
        stop();
        return false;
    }
    webpAnimationDecoder_ = WebPAnimDecoderNew(&data, &options);
    if (webpAnimationDecoder_ == nullptr) {
        stop();
        return false;
    }

    WebPAnimInfo info{};
    if (!WebPAnimDecoderGetInfo(webpAnimationDecoder_, &info) || info.frame_count < 2) {
        stop();
        return false;
    }
    webpAnimationLoopCount_ = static_cast<int>(info.loop_count);
    webpAnimationCanvasWidth_ = static_cast<int>(info.canvas_width);
    webpAnimationCanvasHeight_ = static_cast<int>(info.canvas_height);
    webpAnimationLoopsCompleted_ = 0;
    webpAnimationPreviousTimestamp_ = 0;

    if (webpAnimationTimer_ == nullptr) {
        webpAnimationTimer_ = new QTimer(this);
        connect(webpAnimationTimer_, &QTimer::timeout, this,
                [this] { (void)advanceWebPFrame(); });
    }
    if (!advanceWebPFrame()) {
        stop();
        return false;
    }
    return true;
}

bool ImageAnimationPlayer::advanceWebPFrame()
{
    if (webpAnimationDecoder_ == nullptr) {
        return false;
    }
    if (!WebPAnimDecoderHasMoreFrames(webpAnimationDecoder_)) {
        ++webpAnimationLoopsCompleted_;
        if (webpAnimationLoopCount_ != 0 &&
            webpAnimationLoopsCompleted_ > webpAnimationLoopCount_) {
            stop();
            return false;
        }
        WebPAnimDecoderReset(webpAnimationDecoder_);
        webpAnimationPreviousTimestamp_ = 0;
    }

    uint8_t *pixels = nullptr;
    int timestamp = 0;
    if (!WebPAnimDecoderGetNext(webpAnimationDecoder_, &pixels, &timestamp) || pixels == nullptr) {
        stop();
        return false;
    }
    const QImage frame(pixels, webpAnimationCanvasWidth_, webpAnimationCanvasHeight_,
                       webpAnimationCanvasWidth_ * 4, QImage::Format_RGBA8888);
    if (frameHandler_) {
        frameHandler_(frame.copy());
    }
    // WebP timestamps are cumulative; each timer interval is the delta from the last frame.
    const int delay =
        animationFrameDelayMilliseconds(timestamp - webpAnimationPreviousTimestamp_);
    webpAnimationPreviousTimestamp_ = timestamp;
    webpAnimationTimer_->start(delay);
    return true;
}
#endif

bool ImageAnimationPlayer::isPlaying() const noexcept
{
#ifdef KETUPAVIEW_HAS_WEBP
    if (webpAnimationDecoder_ != nullptr) {
        return true;
    }
#endif
    return movie_ != nullptr && movie_->state() == QMovie::Running;
}

void ImageAnimationPlayer::stop()
{
#ifdef KETUPAVIEW_HAS_WEBP
    if (webpAnimationTimer_ != nullptr) {
        webpAnimationTimer_->stop();
    }
    if (webpAnimationDecoder_ != nullptr) {
        WebPAnimDecoderDelete(webpAnimationDecoder_);
        webpAnimationDecoder_ = nullptr;
    }
    webpAnimationData_.clear();
    webpAnimationLoopCount_ = 0;
    webpAnimationLoopsCompleted_ = 0;
    webpAnimationPreviousTimestamp_ = 0;
    webpAnimationCanvasWidth_ = 0;
    webpAnimationCanvasHeight_ = 0;
#endif
    if (movie_ != nullptr) {
        movie_->stop();
        delete movie_;
        movie_ = nullptr;
    }
    if (movieBuffer_ != nullptr) {
        delete movieBuffer_;
        movieBuffer_ = nullptr;
    }
}
