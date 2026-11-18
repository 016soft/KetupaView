#pragma once

#include "navigation_performance.h"

#include <QSize>
#include <QString>

namespace ketupaview::ui {

// Image types in traces are a fixed vocabulary: a decoder's format name is
// mapped to one of these codes (ImageFormat event amount), unknown names to
// "other", so a trace never carries free text from a file.
[[nodiscard]] qint64 imageFormatTraceCode(const QString &formatName, bool video = false);
[[nodiscard]] QString imageFormatTraceName(qint64 code);

// What a trace may say about one decode: the type, encoded size (-1 if
// unknown), the decoded pixel size and the full size of the image (which
// differ for a reduced decode), and whether it was cancelled.
struct DecodedImageFacts final {
    QString formatName;
    qint64 encodedBytes = -1;
    QSize decodedSize;
    QSize sourceSize;
    bool video = false;
    bool cancelled = false;
};

// Reports a decode's facts for `operationId` on the current thread. Call
// before recording the ImageDecode, PrefetchDecode or FullResolutionDecode
// span of the same decode.
void traceDecodedImage(NavigationOperationId operationId, const DecodedImageFacts &facts);

} // namespace ketupaview::ui
