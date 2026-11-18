#include "webp_decoder.h"

#include <QCoreApplication>

#include <webp/decode.h>
#include <webp/demux.h>

namespace ketupaview::ui {

ImageDecodeResult decodeWebP(const QByteArray &bytes, const DisplayDecodeTarget &display)
{
    ImageDecodeResult result;
    result.format = QStringLiteral("WEBP");
    WebPBitstreamFeatures features{};
    const auto *data = reinterpret_cast<const uint8_t *>(bytes.constData());
    const VP8StatusCode status = WebPGetFeatures(data, static_cast<size_t>(bytes.size()), &features);
    if (status != VP8_STATUS_OK) {
        result.error = QCoreApplication::translate("ImageDecoder", "Invalid WebP image");
        return result;
    }
    // libwebp is called directly, so QImageReader's allocation limit does not
    // apply. For animations these are the canvas dimensions, which the
    // animation decoder allocates up front.
    if (exceedsImageAllocationLimit(features.width, features.height)) {
        result.error = imageAllocationLimitError();
        return result;
    }

    if (features.has_animation) {
        WebPData webpData;
        WebPDataInit(&webpData);
        // The decoder borrows this byte storage and is deleted before the source buffer leaves scope.
        webpData.bytes = data;
        webpData.size = static_cast<size_t>(bytes.size());
        WebPAnimDecoderOptions options;
        if (!WebPAnimDecoderOptionsInit(&options)) {
            result.error = QCoreApplication::translate("ImageDecoder", "Cannot initialize WebP animation decoder");
            return result;
        }
        options.color_mode = MODE_RGBA;
        WebPAnimDecoder *decoder = WebPAnimDecoderNew(&webpData, &options);
        if (decoder == nullptr) {
            result.error = QCoreApplication::translate("ImageDecoder", "Cannot decode WebP animation");
            return result;
        }
        WebPAnimInfo info{};
        uint8_t *pixels = nullptr;
        int timestamp = 0;
        const bool decoded = WebPAnimDecoderGetInfo(decoder, &info) && info.frame_count > 0 &&
                             WebPAnimDecoderGetNext(decoder, &pixels, &timestamp) &&
                             pixels != nullptr;
        if (decoded) {
            result.image = QImage(pixels, static_cast<int>(info.canvas_width),
                                  static_cast<int>(info.canvas_height),
                                  static_cast<int>(info.canvas_width) * 4,
                                  QImage::Format_RGBA8888).copy();
            result.animated = info.frame_count > 1;
            if (result.animated) {
                result.animationData = bytes;
            }
        }
        WebPAnimDecoderDelete(decoder);
        if (!decoded || result.image.isNull()) {
            result.error = QCoreApplication::translate("ImageDecoder", "Cannot decode WebP animation frame");
        }
        return result;
    }

    result.sourceSize = QSize(features.width, features.height);
    if (display.active()) {
        // libwebp scales while decoding, so only the smaller image is ever
        // allocated (WebP counts as a format that decodes smaller directly).
        if (const auto reduced = reducedDisplaySize(result.sourceSize, display.viewSize)) {
            WebPDecoderConfig config;
            if (WebPInitDecoderConfig(&config)) {
                config.options.use_scaling = 1;
                config.options.scaled_width = reduced->width();
                config.options.scaled_height = reduced->height();
                config.output.colorspace = MODE_RGBA;
                if (WebPDecode(data, static_cast<size_t>(bytes.size()), &config) ==
                    VP8_STATUS_OK) {
                    const WebPRGBABuffer &rgba = config.output.u.RGBA;
                    result.image = QImage(rgba.rgba, config.output.width, config.output.height,
                                          rgba.stride, QImage::Format_RGBA8888).copy();
                    result.reducedForDisplay = !result.image.isNull();
                }
                WebPFreeDecBuffer(&config.output);
                if (result.reducedForDisplay) {
                    return result;
                }
            }
        }
    }
    int width = 0;
    int height = 0;
    uint8_t *pixels = WebPDecodeRGBA(data, static_cast<size_t>(bytes.size()), &width, &height);
    if (pixels == nullptr || width <= 0 || height <= 0) {
        if (pixels != nullptr) {
            WebPFree(pixels);
        }
        result.error = QCoreApplication::translate("ImageDecoder", "Cannot decode WebP image");
        return result;
    }
    result.image = QImage(pixels, width, height, width * 4, QImage::Format_RGBA8888).copy();
    WebPFree(pixels);
    if (result.image.isNull()) {
        result.error = QCoreApplication::translate("ImageDecoder", "Cannot decode WebP image");
    }
    return result;
}

} // namespace ketupaview::ui
