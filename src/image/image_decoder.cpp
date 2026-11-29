#include "image_decoder.h"

#include "cancellable_read_device.h"
#include "../performance/navigation_performance.h"
#include "../performance/storage_read_meter.h"
#include "../video/video_formats.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/archive/archive_format.h>
#include <ketupaview/core/cancellation.h>

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTemporaryFile>
#include <QStorageInfo>
#include <QStandardPaths>
#include <QImageReader>
#include <QCoreApplication>

#ifdef KETUPAVIEW_HAS_WEBP
#include "webp_decoder.h"
#endif

#include <cstdint>
#include <optional>
#include <string>

namespace ketupaview::ui {
namespace {

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

ImageDecodeResult cancelledDecode()
{
    ImageDecodeResult result;
    result.error = QCoreApplication::translate("ImageDecoder", "Image decoding was cancelled");
    result.cancelled = true;
    return result;
}

// Drops what a cancelled decode produced but keeps what diagnostics know
// about the image (its type and sizes).
void markCancelled(ImageDecodeResult &result)
{
    ImageDecodeResult cancelled = cancelledDecode();
    cancelled.format = result.format;
    cancelled.encodedBytes = result.encodedBytes;
    cancelled.sourceSize = result.sourceSize;
    result = std::move(cancelled);
}

// Decodes through a CancellableReadDevice so a navigation that moves on stops
// the read early. A read cut short still returns a partly grey image, so the
// cancellation is checked again afterwards and the pixels are discarded.
void readCancellably(QIODevice *input, QByteArray format, const ImageReference &source,
                     bool autoOrientation, const DisplayDecodeTarget &display,
                     bool measureStorage, ImageDecodeResult &result)
{
    if (ketupaview::cancellationRequested()) {
        markCancelled(result);
        return;
    }
    if (format.isEmpty()) {
        // Detect the format before wrapping. Once cancelled, the wrapper shows
        // no data, and Qt would then probe every plugin (LibRaw, behind the
        // RAW plugin, even throws and catches internally while rejecting it).
        format = QImageReader(input).format();
        input->seek(0);
    }
    CancellableReadDevice device(input, measureStorage);
    device.open(QIODevice::ReadOnly);
    QImageReader reader(&device, format);
    // With a known format, use only its handler; never fall back to probing.
    reader.setAutoDetectImageFormat(format.isEmpty());
    reader.setAutoTransform(autoOrientation);
    result.animated = mayBeAnimatedSource(source) && reader.supportsAnimation();
    result.format = imageFormatName(QString::fromLatin1(reader.format()));
    // Animations play from the encoded data at full size.
    std::optional<ReducedImageRead> reduced;
    if (!result.animated) {
        reduced.emplace(reader, reader.format(), display, autoOrientation);
        result.sourceSize = reduced->sourceSize();
    }
    result.image = reader.read();
    result.error = reader.errorString();
    if (ketupaview::cancellationRequested()) {
        markCancelled(result);
        return;
    }
    if (reduced) {
        result.image = reduced->finish(std::move(result.image));
        result.reducedForDisplay = reduced->reduced();
        result.sourceSize = reduced->sourceSize();
    }
    if (!result.sourceSize.isValid() && !result.image.isNull()) {
        result.sourceSize = result.image.size();
    }
    if (ketupaview::cancellationRequested()) {
        markCancelled(result);
    }
}

QString sourceSuffix(const ImageReference &source)
{
    const QString path = source.isArchiveEntry() ? fromUtf8(source.entryPath)
                                                  : fromUtf8(source.containerPath);
    return QFileInfo(path).suffix().toLower();
}

QByteArray formatOverrideForAlias(const ImageReference &source)
{
    const QString suffix = sourceSuffix(source);
    if (suffix == QStringLiteral("jpe") || suffix == QStringLiteral("jps")) {
        return QByteArrayLiteral("jpeg");
    }
    if (suffix == QStringLiteral("pnm")) {
        return QByteArrayLiteral("ppm");
    }
    if (suffix == QStringLiteral("picon")) {
        return QByteArrayLiteral("xpm");
    }
    // KImageFormats' LibRaw handler accepts the raw key but does not advertise
    // DCS separately; selecting that handler lets LibRaw inspect the content.
    if (suffix == QStringLiteral("dcs")) {
        return QByteArrayLiteral("raw");
    }
    return {};
}

ketupaview::archive::ReadResult readArchiveMember(const ImageReference &source,
                                                  std::int64_t maxBytes,
                                                  ketupaview::archive::MemberSink *sink = nullptr)
{
    const QString archivePath = fromUtf8(source.containerPath);
    const QString entryPath = fromUtf8(source.entryPath);
    const auto archiveFormat = ketupaview::archive::archiveFormatForPath(archivePath);
    const bool validateGenericArchiveRevision =
        archiveFormat != ketupaview::archive::ArchiveFormat::Zip &&
        archiveFormat != ketupaview::archive::ArchiveFormat::Cbz;
    const auto archiveMatchesListing = [&source, &archivePath,
                                        validateGenericArchiveRevision] {
        if (!validateGenericArchiveRevision) {
            // ZIP/CBZ's indexed libzip path already validates its own snapshot;
            // avoid adding metadata I/O to that optimized read path.
            return true;
        }
        if (source.sourceSizeBytes < 0 || source.sourceModifiedTimeMs < 0) {
            return true;
        }
        const QFileInfo current(archivePath);
        return current.isFile() && current.size() == source.sourceSizeBytes &&
               current.lastModified().toMSecsSinceEpoch() == source.sourceModifiedTimeMs;
    };
    if (!archiveMatchesListing()) {
        ketupaview::archive::ReadResult changed;
        changed.backendAvailable = ketupaview::archive::isAvailable();
        changed.error = QCoreApplication::translate(
            "ImageDecoder", "Archive changed since its images were listed");
        return changed;
    }
    ketupaview::archive::ReadResult result;
    if (source.zipCentralDirectoryIndex >= 0) {
        const ketupaview::archive::ZipEntryLocator locator{
            source.zipCentralDirectoryIndex, source.zipListingArchiveSizeBytes,
            source.zipListingArchiveModifiedTimeMs, source.fileSizeBytes,
            source.modifiedTimeSeconds, source.zipCrc32};
        result = ketupaview::archive::readImageEntry(archivePath, entryPath, locator, maxBytes,
                                                     sink);
    } else {
        result = ketupaview::archive::readImageEntry(archivePath, entryPath, maxBytes, sink);
    }
    if (!archiveMatchesListing()) {
        result.bytes.clear();
        result.error = QCoreApplication::translate(
            "ImageDecoder", "Archive changed while an image was being read");
        result.sizeLimitExceeded = false;
    }
    return result;
}


} // namespace

bool exceedsImageAllocationLimit(qint64 width, qint64 height)
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    const qint64 limitMiB = QImageReader::allocationLimit();
    if (limitMiB <= 0) {
        return false;
    }
    constexpr qint64 BytesPerPixel = 4;
    const qint64 limitBytes = limitMiB * 1024 * 1024;
    return width > limitBytes / BytesPerPixel / height;
}

namespace {

bool exceedsImageFileSizeLimit(qint64 fileSizeBytes)
{
    const qint64 limitMiB = QImageReader::allocationLimit();
    return limitMiB > 0 && fileSizeBytes > limitMiB * 1024 * 1024;
}

} // namespace

QString imageAllocationLimitError()
{
    return QCoreApplication::translate(
        "ImageDecoder", "Image dimensions exceed the image allocation limit");
}

QStringList imageFileExtensions()
{
    QStringList extensions;
    for (const QByteArray &format : QImageReader::supportedImageFormats()) {
        extensions.append(QString::fromLatin1(format).toLower());
    }
#ifdef KETUPAVIEW_HAS_WEBP
    if (!extensions.contains(QStringLiteral("webp"))) {
        extensions.append(QStringLiteral("webp"));
    }
#endif
    // Qt plugins do not consistently include every accepted suffix in their
    // format list. These aliases also drive folder and archive discovery.
    extensions.append({
        QStringLiteral("jpe"), QStringLiteral("jps"), QStringLiteral("pnm"),
        QStringLiteral("picon"), QStringLiteral("tiff"), QStringLiteral("jp2"),
        QStringLiteral("ani"), QStringLiteral("arw"), QStringLiteral("cr2"),
        QStringLiteral("cr3"), QStringLiteral("dcs"), QStringLiteral("dng"),
        QStringLiteral("ff"), QStringLiteral("xcf"), QStringLiteral("iff"),
        QStringLiteral("ilbm"), QStringLiteral("lbm"), QStringLiteral("kra"),
        QStringLiteral("ora"), QStringLiteral("pxr"), QStringLiteral("tim"),
        QStringLiteral("pfm"), QStringLiteral("phm"), QStringLiteral("psd"),
        QStringLiteral("psb"), QStringLiteral("pdd"), QStringLiteral("psdt"),
        QStringLiteral("hdr"), QStringLiteral("sct"), QStringLiteral("im1"),
        QStringLiteral("im8"), QStringLiteral("im24"), QStringLiteral("im32"),
        QStringLiteral("ras"), QStringLiteral("sun"),
        QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("hif")});
    extensions.removeDuplicates();
    return extensions;
}

PageFormats pageFormatsFor(bool videoPages)
{
    PageFormats formats;
    formats.extensions = imageFileExtensions();
    if (videoPages) {
        formats.videoExtensions = videoFileExtensions();
        formats.extensions.append(formats.videoExtensions);
        formats.extensions.removeDuplicates();
    }
    return formats;
}

QString imageFormatName(QString format)
{
    format = format.trimmed().toUpper();
    if (format == QStringLiteral("JPG") || format == QStringLiteral("JPE")) {
        return QStringLiteral("JPEG");
    }
    if (format == QStringLiteral("TIF")) {
        return QStringLiteral("TIFF");
    }
    return format;
}

QString imageFormatFromSource(const ImageReference &source)
{
    return imageFormatName(sourceSuffix(source));
}

QString imageSourceDisplayName(const ImageReference &source)
{
    return source.isArchiveEntry() ? QFileInfo(fromUtf8(source.entryPath)).fileName()
                                   : QFileInfo(fromUtf8(source.containerPath)).fileName();
}

bool isGifSource(const ImageReference &source)
{
    return sourceSuffix(source) == QStringLiteral("gif");
}

bool isAniSource(const ImageReference &source)
{
    return sourceSuffix(source) == QStringLiteral("ani");
}

bool isWebPSource(const ImageReference &source)
{
    return sourceSuffix(source) == QStringLiteral("webp");
}

bool mayBeAnimatedSource(const ImageReference &source)
{
    // Videos are never decoded to pixels, so like animations they bypass the
    // decoded-image cache and neighbour prefetch. The check is by suffix alone:
    // with video pages off such a file cannot be decoded either.
    return isGifSource(source) || isAniSource(source) || isWebPSource(source) ||
           hasVideoFileExtension(source);
}

namespace {

void setArchiveReadError(ImageDecodeResult &result, const ketupaview::archive::ReadResult &read,
                         const QString &emptyError)
{
    result.error = read.error.isEmpty() ? emptyError : read.error;
    result.archiveSizeLimitExceeded = read.sizeLimitExceeded;
    result.archivePasswordRequired = read.passwordRequired;
}

// Extracts a video member to a temporary file beside the system's other
// temporary files. On failure (or cancellation) the partial file is removed
// with its QTemporaryFile.
std::shared_ptr<QTemporaryFile> extractVideoMember(const ImageReference &source,
                                                   std::int64_t maxArchiveBytes,
                                                   ImageDecodeResult &result)
{
    const QString suffix = sourceSuffix(source);
    auto file = std::make_unique<QTemporaryFile>(
        QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QStringLiteral("ketupaview-video-XXXXXX") +
                      (suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix)));
    if (!file->open()) {
        result.error = QCoreApplication::translate(
            "ImageDecoder", "Cannot create a temporary file for the video: %1")
                           .arg(file->errorString());
        return {};
    }
    const QStorageInfo storage(QFileInfo(file->fileName()).absolutePath());
    if (source.fileSizeBytes > 0 && storage.isValid() &&
        storage.bytesAvailable() < source.fileSizeBytes) {
        result.error = QCoreApplication::translate(
            "ImageDecoder", "Not enough free disk space to extract the video");
        return {};
    }
    ketupaview::archive::MemberSink sink;
    sink.write = [&file](const char *data, std::int64_t size) {
        return file->write(data, size) == size;
    };
    sink.restart = [&file] { return file->resize(0) && file->seek(0); };
    const auto read = readArchiveMember(source, maxArchiveBytes, &sink);
    if (!read.error.isEmpty() || file->size() == 0 || !file->flush()) {
        setArchiveReadError(result, read,
                            QCoreApplication::translate("ImageDecoder",
                                                        "Archive video entry is empty"));
        return {};
    }
    // Closed, so the player can open it by name on every platform; the file
    // itself stays until the QTemporaryFile is destroyed.
    file->close();
    if (QCoreApplication *application = QCoreApplication::instance()) {
        file->moveToThread(application->thread());
    }
    return std::shared_ptr<QTemporaryFile>(file.release());
}

} // namespace

// Video pages are played by Qt Multimedia, not decoded here. A file on disk is
// opened by the player itself. An archive member is read here, on the worker,
// within the archive entry size limit: into memory up to `maxInMemoryBytes`,
// otherwise into a temporary file the player opens by name.
ImageDecodeResult loadVideoPage(const ImageReference &source, std::int64_t maxArchiveBytes,
                                std::int64_t maxInMemoryBytes)
{
    ImageDecodeResult result;
    result.video = true;
    result.format = sourceSuffix(source).toUpper();
    if (source.isArchiveEntry()) {
        const std::int64_t inMemoryLimit = maxArchiveBytes > 0
            ? std::min(maxArchiveBytes, maxInMemoryBytes)
            : maxInMemoryBytes;
        // Larger than memory allows, but within the entry limit.
        const bool extractable = maxArchiveBytes == 0 || maxArchiveBytes > inMemoryLimit;
        bool extract = extractable && source.fileSizeBytes > inMemoryLimit;
        if (!extract) {
            auto bytes = readArchiveMember(source, inMemoryLimit);
            if (bytes.error.isEmpty() && !bytes.bytes.isEmpty()) {
                result.videoData = std::move(bytes.bytes);
            } else if (bytes.sizeLimitExceeded && extractable &&
                       !ketupaview::cancellationRequested()) {
                // The listing understated the size; extract after all.
                extract = true;
            } else {
                setArchiveReadError(result, bytes,
                                    QCoreApplication::translate(
                                        "ImageDecoder", "Archive video entry is empty"));
                return result;
            }
        }
        if (extract) {
            result.videoFile = extractVideoMember(source, maxArchiveBytes, result);
            if (!result.videoFile) {
                return result;
            }
        }
    } else if (!QFileInfo(fromUtf8(source.containerPath)).isReadable()) {
        result.error = QCoreApplication::translate("ImageDecoder", "The video file cannot be read");
        return result;
    }
    if (ketupaview::cancellationRequested()) {
        return cancelledDecode();
    }
    // The canvas keeps a (hidden) frame so "has an image" checks hold for videos.
    result.image = QImage(1, 1, QImage::Format_RGB32);
    result.image.fill(Qt::black);
    return result;
}

DecodedImageFacts decodedImageFacts(const ImageDecodeResult &result,
                                    const ImageReference &source)
{
    DecodedImageFacts facts;
    facts.formatName = result.format.isEmpty() ? imageFormatFromSource(source) : result.format;
    facts.encodedBytes = result.encodedBytes;
    facts.decodedSize = result.image.size();
    facts.sourceSize = result.sourceSize;
    facts.video = result.video;
    facts.cancelled = result.cancelled ||
                      (result.image.isNull() && ketupaview::cancellationRequested());
    return facts;
}

ImageDecodeResult decodeImage(const ImageReference &source, bool autoOrientation,
                              std::int64_t maxArchiveImageBytes,
                              const DisplayDecodeTarget &display)
{
    // Collects the storage waits of this decode while tracing.
    std::optional<StorageReadMeter::Scope> storageReads;
    if (NavigationPerformance::enabled()) {
        storageReads.emplace(source.isArchiveEntry());
    }
    ImageDecodeResult result;
#ifdef KETUPAVIEW_HAS_WEBP
    if (isWebPSource(source)) {
        QByteArray webpBytes;
        if (source.isArchiveEntry()) {
            const auto bytes = readArchiveMember(source, maxArchiveImageBytes);
            if (!bytes.error.isEmpty() || bytes.bytes.isEmpty()) {
                result.error = bytes.error.isEmpty() ? QCoreApplication::translate("ImageDecoder", "Archive WebP entry is empty")
                                                     : bytes.error;
                result.archiveSizeLimitExceeded = bytes.sizeLimitExceeded;
                result.archivePasswordRequired = bytes.passwordRequired;
                return result;
            }
            return decodeImageData(source, bytes.bytes, autoOrientation, display);
        } else {
            QFile file(fromUtf8(source.containerPath));
            if (!file.open(QIODevice::ReadOnly)) {
                result.error = file.errorString();
                return result;
            }
            // libwebp needs the whole file in memory. A file larger than the
            // decoded-image budget cannot be a usable image, so reject it from
            // its size instead of reading it (QImageReader formats get this
            // bound from Qt; archive members from their own size limits).
            if (exceedsImageFileSizeLimit(file.size())) {
                result.error = QCoreApplication::translate(
                    "ImageDecoder", "Image file exceeds the image allocation limit");
                return result;
            }
            const qint64 readStarted = storageReads ? NavigationPerformance::nowNs() : 0;
            webpBytes = file.readAll();
            if (storageReads) {
                StorageReadMeter::add(NavigationPerformance::nowNs() - readStarted,
                                      webpBytes.size());
            }
            if (file.error() != QFileDevice::NoError) {
                result.error = file.errorString();
                return result;
            }
        }
        // An animated WebP plays from the bytes at full size; decodeWebP
        // only reduces still images.
        ImageDecodeResult webp = decodeWebP(webpBytes, display);
        webp.encodedBytes = webpBytes.size();
        if (ketupaview::cancellationRequested()) {
            markCancelled(webp);
        }
        return webp;
    }
#endif
    if (ketupaview::cancellationRequested()) {
        return cancelledDecode();
    }
    if (!source.isArchiveEntry()) {
        const QString path = fromUtf8(source.containerPath);
        QByteArray format = formatOverrideForAlias(source);
        if (format.isEmpty()) {
            // The same detection as reading by file name: suffix, then content.
            format = QImageReader(path).format();
        }
        QFile file(path);
        if (!format.isEmpty() && file.open(QIODevice::ReadOnly)) {
            result.encodedBytes = file.size();
            readCancellably(&file, format, source, autoOrientation, display, true, result);
            return result;
        }
        // Unknown format or unreadable file: keep QImageReader's own errors.
        QImageReader reader(path);
        const QByteArray formatOverride = formatOverrideForAlias(source);
        if (!formatOverride.isEmpty()) {
            reader.setFormat(formatOverride);
        }
        reader.setAutoTransform(autoOrientation);
        result.animated = mayBeAnimatedSource(source) && reader.supportsAnimation();
        result.image = reader.read();
        result.format = imageFormatName(QString::fromLatin1(reader.format()));
        result.error = reader.errorString();
        return result;
    }

    const auto bytes = readArchiveMember(source, maxArchiveImageBytes);
    if (!bytes.error.isEmpty() || bytes.bytes.isEmpty()) {
        result.error = bytes.error.isEmpty() ? QCoreApplication::translate("ImageDecoder", "Archive image entry is empty")
                                             : bytes.error;
        result.cancelled = ketupaview::cancellationRequested();
        result.archiveSizeLimitExceeded = bytes.sizeLimitExceeded;
        result.archivePasswordRequired = bytes.passwordRequired;
        return result;
    }
    return decodeImageData(source, bytes.bytes, autoOrientation, display);
}

ImageDecodeResult decodeImageData(const ImageReference &source, const QByteArray &bytes,
                                  bool autoOrientation, const DisplayDecodeTarget &display)
{
#ifdef KETUPAVIEW_HAS_WEBP
    if (isWebPSource(source)) {
        // An animated WebP plays from the bytes at full size; decodeWebP
        // only reduces still images.
        ImageDecodeResult webp = decodeWebP(bytes, display);
        webp.encodedBytes = bytes.size();
        if (ketupaview::cancellationRequested()) {
            markCancelled(webp);
        }
        return webp;
    }
#endif
    ImageDecodeResult result;
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        result.error = buffer.errorString();
        return result;
    }
    result.encodedBytes = bytes.size();
    readCancellably(&buffer, formatOverrideForAlias(source), source, autoOrientation, display,
                    false, result);
    if (result.animated) {
        // Keep archive bytes in the result because playback starts after this reader is destroyed.
        result.animationData = bytes;
    }
    return result;
}

} // namespace ketupaview::ui
