#include "video_page_loading.h"

#include "archive_member_read.h"

#include "core/cancellation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryFile>

#include <algorithm>

namespace ketupaview::ui {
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
    const QString suffix = imageSourceSuffix(source);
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
    result.format = imageSourceSuffix(source).toUpper();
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
    } else if (!QFileInfo(QString::fromStdString(source.containerPath)).isReadable()) {
        result.error = QCoreApplication::translate("ImageDecoder", "The video file cannot be read");
        return result;
    }
    if (ketupaview::cancellationRequested()) {
        return cancelledImageDecode();
    }
    // The canvas keeps a (hidden) frame so "has an image" checks hold for videos.
    result.image = QImage(1, 1, QImage::Format_RGB32);
    result.image.fill(Qt::black);
    return result;
}

} // namespace ketupaview::ui
