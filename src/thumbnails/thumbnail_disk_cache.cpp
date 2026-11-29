#include "thumbnail_disk_cache.h"

#include <ketupaview/core/collection_path.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

const QString FileSuffix = QStringLiteral(".thumb");
// Raised when thumbnails are made differently (size, format), so old files
// are no longer read and age out.
constexpr char ThumbnailFormatVersion[] = "ketupaview-thumbnail-v1";
// A hit refreshes the file's time at most this often, so browsing a cached
// collection does not rewrite metadata for every thumbnail shown.
constexpr qint64 TouchIntervalMs = 60LL * 60LL * 1000LL;

const QRegularExpression &thumbnailFileName()
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{64}\\.thumb$"));
    return pattern;
}

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QFileInfoList thumbnailFiles(const QString &directory)
{
    QFileInfoList files;
    if (directory.isEmpty()) {
        return files;
    }
    const QFileInfoList entries =
        QDir(directory).entryInfoList({QStringLiteral("*") + FileSuffix}, QDir::Files);
    for (const QFileInfo &entry : entries) {
        if (thumbnailFileName().match(entry.fileName()).hasMatch()) {
            files.append(entry);
        }
    }
    return files;
}

} // namespace

ThumbnailSourceRevision thumbnailSourceRevision(const ImageReference &page)
{
    const QFileInfo info(fromUtf8(page.containerPath));
    if (!info.isFile()) {
        return {};
    }
    return {info.size(), info.lastModified().toMSecsSinceEpoch()};
}

void ThumbnailDiskCache::setDirectory(QString directory)
{
    directory_ = std::move(directory);
}

void ThumbnailDiskCache::setKey(QByteArray key)
{
    key_ = std::move(key);
}

QString ThumbnailDiskCache::filePath(const ImageReference &page,
                                     const ThumbnailSourceRevision &revision) const
{
    if (directory_.isEmpty() || key_.isEmpty() || !revision.valid()) {
        return {};
    }
    const QString container =
        ketupaview::normalizedCollectionPath(QFileInfo(fromUtf8(page.containerPath))
                                                 .absoluteFilePath());
    QByteArray identity(ThumbnailFormatVersion);
    identity.append('\0').append(container.toUtf8());
    identity.append('\0').append(page.entryPath.data(),
                                 static_cast<qsizetype>(page.entryPath.size()));
    identity.append('\0').append(QByteArray::number(revision.sizeBytes));
    identity.append('\0').append(QByteArray::number(revision.modifiedTimeMs));
    identity.append('\0').append(QByteArray::number(page.fileSizeBytes));
    const QByteArray name =
        QMessageAuthenticationCode::hash(identity, key_, QCryptographicHash::Sha256).toHex();
    return QDir(directory_).filePath(QString::fromLatin1(name) + FileSuffix);
}

QImage ThumbnailDiskCache::read(const ImageReference &page,
                                const ThumbnailSourceRevision &revision) const
{
    const QString path = filePath(page, revision);
    if (path.isEmpty()) {
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QImageReader reader(&file);
    reader.setDecideFormatFromContent(true);
    QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (QFileInfo(file).lastModified().msecsTo(now) > TouchIntervalMs) {
        // Windows changes file times only through a handle opened for writing.
        QFile touch(path);
        if (touch.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
            (void)touch.setFileTime(now, QFileDevice::FileModificationTime);
        }
    }
    return image;
}

bool ThumbnailDiskCache::contains(const ImageReference &page,
                                  const ThumbnailSourceRevision &revision) const
{
    const QString path = filePath(page, revision);
    return !path.isEmpty() && QFileInfo::exists(path);
}

bool ThumbnailDiskCache::write(const ImageReference &page,
                               const ThumbnailSourceRevision &revision,
                               const QImage &thumbnail) const
{
    const QString path = filePath(page, revision);
    if (path.isEmpty() || thumbnail.isNull() || !QDir().mkpath(directory_)) {
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const bool transparent = thumbnail.hasAlphaChannel();
    if (!thumbnail.save(&file, transparent ? "PNG" : "JPEG", transparent ? -1 : 85)) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

ThumbnailDiskCache::Usage ThumbnailDiskCache::usage() const
{
    Usage usage;
    for (const QFileInfo &file : thumbnailFiles(directory_)) {
        usage.bytes += file.size();
        ++usage.files;
    }
    return usage;
}

int ThumbnailDiskCache::prune(qint64 maximumBytes) const
{
    QFileInfoList files = thumbnailFiles(directory_);
    qint64 total = 0;
    for (const QFileInfo &file : files) {
        total += file.size();
    }
    if (total <= maximumBytes) {
        return 0;
    }
    std::sort(files.begin(), files.end(), [](const QFileInfo &left, const QFileInfo &right) {
        return left.lastModified() < right.lastModified();
    });
    int removed = 0;
    for (const QFileInfo &file : files) {
        if (total <= maximumBytes) {
            break;
        }
        if (QFile::remove(file.absoluteFilePath())) {
            total -= file.size();
            ++removed;
        }
    }
    return removed;
}

int ThumbnailDiskCache::clear() const
{
    int removed = 0;
    for (const QFileInfo &file : thumbnailFiles(directory_)) {
        if (QFile::remove(file.absoluteFilePath())) {
            ++removed;
        }
    }
    return removed;
}

} // namespace ketupaview::ui
