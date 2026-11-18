#pragma once

#include "image_decoder.h"

#include <QByteArray>

namespace ketupaview::ui {

// Decodes WebP data with libwebp (called directly: Qt's WebP plugin is not
// always available). An animation yields its first frame plus the data to
// play; a still image may be decoded smaller for `display`, which libwebp
// does while decoding.
[[nodiscard]] ImageDecodeResult decodeWebP(const QByteArray &bytes,
                                           const DisplayDecodeTarget &display);

} // namespace ketupaview::ui
