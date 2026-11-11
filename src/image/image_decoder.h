#pragma once

#include "image_source_catalog.h"
#include "page_formats.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/image_sequence.h>

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>

#include <memory>

class QTemporaryFile;

namespace ketupaview::ui {

struct ImageDecodeResult final {
    QImage image;
    // The encoded animation an archive member's animated image plays from.
    QByteArray animationData;
    QString format;
    bool animated = false;
    // A video page: `image` is only a placeholder frame and, for archive
    // members, `videoData` holds the encoded video for the player.
    bool video = false;
    QByteArray videoData;
    // A video member too large for memory, extracted to a closed temporary
    // file that is removed when the last owner lets go of it. Created on the
    // worker and moved to the application thread.
    std::shared_ptr<QTemporaryFile> videoFile;
    bool archiveSizeLimitExceeded = false;
    bool archivePasswordRequired = false;
    QString error;
    qint64 workerCompletedAtNs = 0;
    // Set by the loading layer, not the decoder: the revision of the file or
    // outer archive the pixels were decoded from, taken on the worker.
    CollectionRevision sourceRevision;
};

// Image suffixes only (no videos).
[[nodiscard]] QStringList imageFileExtensions();
// Page formats: the image suffixes, plus the video suffixes (which share
// folder and archive discovery and navigation with images) when video pages
// are on. Revision 0; the loading layer numbers the values it is given.
[[nodiscard]] PageFormats pageFormatsFor(bool videoPages);
[[nodiscard]] QString imageFormatName(QString format);
[[nodiscard]] QString imageFormatFromSource(const ImageReference &source);
[[nodiscard]] QString imageSourceDisplayName(const ImageReference &source);
[[nodiscard]] bool isGifSource(const ImageReference &source);
[[nodiscard]] bool isAniSource(const ImageReference &source);
[[nodiscard]] bool isWebPSource(const ImageReference &source);
[[nodiscard]] bool mayBeAnimatedSource(const ImageReference &source);

// True when a width x height RGBA buffer would exceed QImageReader's
// process-wide allocation limit. Used for codecs called outside QImageReader.
[[nodiscard]] bool exceedsImageAllocationLimit(qint64 width, qint64 height);
[[nodiscard]] QString imageAllocationLimitError();

// A video page: reads an archive member's bytes for the player (a file on disk
// is only checked for readability) and returns a placeholder frame.
// An archive member larger than `maxInMemoryBytes` is extracted to a
// temporary file (ImageDecodeResult::videoFile), checking free space first;
// the extraction stops when the decode is cancelled.
[[nodiscard]] ImageDecodeResult loadVideoPage(
    const ImageReference &source, std::int64_t maxArchiveBytes,
    std::int64_t maxInMemoryBytes = ketupaview::archive::MaxInMemoryVideoEntryBytes);

// Decode a still or animated image (never a video, see loadVideoPage) on the
// caller's worker thread. All readers and archive buffers are local to
// the call so concurrent decodes do not share mutable Qt or codec state.
[[nodiscard]] ImageDecodeResult decodeImage(const ImageReference &source,
                                           bool autoOrientation,
                                           std::int64_t maxArchiveImageBytes =
                                               ketupaview::archive::MaxImageEntryBytes);

} // namespace ketupaview::ui
