#pragma once

#include "image_decoder.h"

#include "archive/archive_backend.h"

#include <cstdint>

namespace ketupaview::ui {

// A video page: reads an archive member's bytes for the player (a file on disk
// is only checked for readability) and returns a placeholder frame.
// An archive member larger than `maxInMemoryBytes` is extracted to a
// temporary file (ImageDecodeResult::videoFile), checking free space first;
// the extraction stops when the decode is cancelled.
[[nodiscard]] ImageDecodeResult loadVideoPage(
    const ImageReference &source, std::int64_t maxArchiveBytes,
    std::int64_t maxInMemoryBytes = ketupaview::archive::MaxInMemoryVideoEntryBytes);

} // namespace ketupaview::ui
