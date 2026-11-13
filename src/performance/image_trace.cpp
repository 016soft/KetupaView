#include "image_trace.h"

#include <array>
#include <utility>

namespace ketupaview::ui {
namespace {

// Code 0 is "other"; code N is TraceNames[N - 1]. Append only: codes are
// stored in traces.
constexpr std::array<const char *, 23> TraceNames{
    "jpeg", "png", "webp", "gif", "bmp", "tiff", "avif", "heif", "jxl", "jp2", "ico", "svg",
    "ani", "psd", "raw", "exr", "hdr", "tga", "qoi", "pnm", "xcf", "dds", "video"};

// Decoder format names (upper case) that differ from their trace name.
constexpr std::array<std::pair<const char *, const char *>, 22> Aliases{{
    {"JPG", "jpeg"}, {"JPE", "jpeg"}, {"JPS", "jpeg"}, {"TIF", "tiff"},
    {"HEIC", "heif"}, {"HIF", "heif"}, {"J2K", "jp2"}, {"JPF", "jp2"},
    {"CUR", "ico"}, {"SVGZ", "svg"}, {"PSB", "psd"}, {"PDD", "psd"},
    {"ARW", "raw"}, {"CR2", "raw"}, {"CR3", "raw"}, {"DNG", "raw"},
    {"NEF", "raw"}, {"PBM", "pnm"}, {"PGM", "pnm"}, {"PPM", "pnm"},
    {"PFM", "hdr"}, {"PIC", "hdr"},
}};

qint64 codeOf(QLatin1StringView name)
{
    for (std::size_t index = 0; index < TraceNames.size(); ++index) {
        if (name == QLatin1StringView(TraceNames[index])) {
            return static_cast<qint64>(index) + 1;
        }
    }
    return 0;
}

} // namespace

qint64 imageFormatTraceCode(const QString &formatName, bool video)
{
    if (video) {
        return codeOf(QLatin1StringView("video"));
    }
    const QString upper = formatName.trimmed().toUpper();
    for (const auto &[alias, name] : Aliases) {
        if (upper == QLatin1StringView(alias)) {
            return codeOf(QLatin1StringView(name));
        }
    }
    const QString lower = upper.toLower();
    for (std::size_t index = 0; index + 1 < TraceNames.size(); ++index) {
        if (lower == QLatin1StringView(TraceNames[index])) {
            return static_cast<qint64>(index) + 1;
        }
    }
    return 0;
}

QString imageFormatTraceName(qint64 code)
{
    if (code < 1 || code > static_cast<qint64>(TraceNames.size())) {
        return QStringLiteral("other");
    }
    return QString::fromLatin1(TraceNames[static_cast<std::size_t>(code - 1)]);
}

void traceDecodedImage(NavigationOperationId operationId, const DecodedImageFacts &facts)
{
    if (!NavigationPerformance::enabled()) {
        return;
    }
    NavigationPerformance::instant(operationId, NavigationPerfStage::ImageFormat,
                                   imageFormatTraceCode(facts.formatName, facts.video));
    NavigationPerformance::instant(operationId, NavigationPerfStage::ImageEncodedBytes,
                                   facts.encodedBytes, facts.encodedBytes >= 0);
    NavigationPerformance::instant(operationId, NavigationPerfStage::ImageDecodedWidth,
                                   facts.decodedSize.width());
    NavigationPerformance::instant(operationId, NavigationPerfStage::ImageDecodedHeight,
                                   facts.decodedSize.height());
    if (facts.sourceSize.isValid()) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::ImageSourceWidth,
                                       facts.sourceSize.width());
        NavigationPerformance::instant(operationId, NavigationPerfStage::ImageSourceHeight,
                                       facts.sourceSize.height());
    }
    if (facts.cancelled) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::ImageDecodeCancelled);
    }
}

} // namespace ketupaview::ui
