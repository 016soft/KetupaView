#include "thumbnail_generator.h"

#include "image/background_task.h"
#include "image/image_decoder.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/archive/archive_format.h>

#include <QDeadlineTimer>
#include <QHash>
#include <QMetaObject>
#include <QStringList>
#include <QThread>

#include <utility>

namespace ketupaview::ui {
namespace {

// Pages decoded at once for the overview. Kept low so that turning pages in
// the main window, which has its own threads, stays responsive.
constexpr int PageThreads = 2;
// The disk cache is trimmed to its limit after this many new thumbnails.
constexpr int WritesBetweenPrunes = 64;

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

DisplayDecodeTarget thumbnailDecodeTarget()
{
    return {QSize(ThumbnailEdgePixels, ThumbnailEdgePixels),
            ketupaview::ReducedDecoding::AllFormats};
}

QImage thumbnailFrom(const ImageDecodeResult &decoded)
{
    QImage image = decoded.image;
    if (image.isNull()) {
        return {};
    }
    if (image.width() > ThumbnailEdgePixels || image.height() > ThumbnailEdgePixels) {
        image = image.scaled(ThumbnailEdgePixels, ThumbnailEdgePixels, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    }
    return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied
                                                         : QImage::Format_RGB32);
}

} // namespace

ThumbnailGenerator::ThumbnailGenerator(QObject *parent)
    : QObject(parent)
    , cancellation_(ketupaview::makeCancellationFlag())
{
    pagePool_.setMaxThreadCount(PageThreads);
    archivePool_.setMaxThreadCount(1);
    maintenancePool_.setMaxThreadCount(1);
    pagePool_.setThreadPriority(QThread::LowPriority);
    archivePool_.setThreadPriority(QThread::LowPriority);
}

ThumbnailGenerator::~ThumbnailGenerator()
{
    (void)shutdown(-1);
    maintenancePool_.waitForDone();
}

bool ThumbnailGenerator::needsArchivePass(const ImageReference &page)
{
    if (!page.isArchiveEntry()) {
        return false;
    }
    const auto format = ketupaview::archive::archiveFormatForPath(fromUtf8(page.containerPath));
    return format != ketupaview::archive::ArchiveFormat::Zip &&
           format != ketupaview::archive::ArchiveFormat::Cbz;
}

void ThumbnailGenerator::setSettings(ThumbnailDiskCache cache, qint64 cacheLimitBytes,
                                     std::int64_t maxArchiveImageBytes)
{
    const bool limitChanged = cacheLimitBytes != cacheLimitBytes_;
    cache_ = std::move(cache);
    cacheLimitBytes_ = cacheLimitBytes;
    maxArchiveImageBytes_ = maxArchiveImageBytes;
    if (limitChanged) {
        pruneLater();
    }
}

quint64 ThumbnailGenerator::setPages(std::shared_ptr<const std::vector<ImageReference>> pages,
                                     PageFormats formats)
{
    cancellation_->store(true);
    cancellation_ = ketupaview::makeCancellationFlag();
    ++generation_;
    pages_ = std::move(pages);
    formats_ = std::move(formats);
    wanted_.clear();
    running_.clear();
    waitingForArchivePass_.clear();
    archivePassStarted_ = false;
    archivePassFinished_ = false;
    return generation_;
}

void ThumbnailGenerator::request(const QList<int> &indices)
{
    wanted_.clear();
    if (!pages_) {
        return;
    }
    const int count = static_cast<int>(pages_->size());
    for (const int index : indices) {
        if (index >= 0 && index < count && !formats_.isVideo((*pages_)[index])) {
            wanted_.append(index);
        }
    }
    startNext();
}

void ThumbnailGenerator::startNext()
{
    while (running_.size() < PageThreads && !wanted_.isEmpty()) {
        const int index = wanted_.takeFirst();
        if (running_.contains(index) || waitingForArchivePass_.contains(index)) {
            continue;
        }
        running_.insert(index);
        const ImageReference page = (*pages_)[index];
        const bool archivePass = needsArchivePass(page);
        startBackgroundTask<Outcome>(
            this, pagePool_,
            [cache = cache_, page, archivePass, limit = maxArchiveImageBytes_,
             cancellation = cancellation_] {
                const ketupaview::CancellationScope scope(cancellation);
                Outcome outcome;
                const ThumbnailSourceRevision revision = thumbnailSourceRevision(page);
                outcome.image = cache.read(page, revision);
                if (!outcome.image.isNull() || ketupaview::cancellationRequested()) {
                    return outcome;
                }
                if (archivePass) {
                    outcome.needsArchivePass = true;
                    return outcome;
                }
                outcome.image =
                    thumbnailFrom(decodeImage(page, true, limit, thumbnailDecodeTarget()));
                outcome.wrote = cache.write(page, revision, outcome.image);
                return outcome;
            },
            [this, generation = generation_, index](Outcome outcome) {
                if (generation != generation_) {
                    return;
                }
                running_.remove(index);
                if (outcome.needsArchivePass && !archivePassFinished_) {
                    waitingForArchivePass_.insert(index);
                    startArchivePass();
                } else {
                    deliver(generation, index, outcome.image, outcome.wrote);
                }
                startNext();
            });
    }
}

void ThumbnailGenerator::startArchivePass()
{
    if (archivePassStarted_ || !pages_ || pages_->empty()) {
        return;
    }
    archivePassStarted_ = true;
    archivePool_.start([this, cache = cache_, pages = pages_, formats = formats_,
                        limit = maxArchiveImageBytes_, cancellation = cancellation_,
                        generation = generation_] {
        const ketupaview::CancellationScope scope(cancellation);
        const QString archivePath = fromUtf8(pages->front().containerPath);
        const ThumbnailSourceRevision revision = thumbnailSourceRevision(pages->front());
        QStringList missing;
        QHash<QString, int> indexByEntry;
        for (std::size_t index = 0; index < pages->size(); ++index) {
            const ImageReference &page = (*pages)[index];
            if (!formats.isVideo(page) && !cache.contains(page, revision)) {
                const QString entry = fromUtf8(page.entryPath);
                missing.append(entry);
                indexByEntry.insert(entry, static_cast<int>(index));
            }
        }
        const auto visit = [&](const QString &entry, ketupaview::archive::ReadResult read) {
            const auto found = indexByEntry.constFind(entry);
            if (found == indexByEntry.cend()) {
                return true;
            }
            const int index = *found;
            const ImageReference &page = (*pages)[static_cast<std::size_t>(index)];
            QImage thumbnail;
            if (read.error.isEmpty() && !read.bytes.isEmpty()) {
                thumbnail = thumbnailFrom(
                    decodeImageData(page, read.bytes, true, thumbnailDecodeTarget()));
            }
            const bool wrote = cache.write(page, revision, thumbnail);
            QMetaObject::invokeMethod(
                this,
                [this, generation, index, thumbnail, wrote] {
                    if (generation == generation_) {
                        waitingForArchivePass_.remove(index);
                    }
                    deliver(generation, index, thumbnail, wrote);
                },
                Qt::QueuedConnection);
            return !ketupaview::cancellationRequested();
        };
        if (!missing.isEmpty()) {
            (void)ketupaview::archive::readImageEntries(archivePath, missing, limit, visit);
        }
        QMetaObject::invokeMethod(
            this,
            [this, generation] {
                if (generation != generation_) {
                    return;
                }
                archivePassFinished_ = true;
                // Members the pass could not read (or that were cached
                // meanwhile) are looked up once more, then reported.
                for (const int index : std::as_const(waitingForArchivePass_)) {
                    wanted_.prepend(index);
                }
                waitingForArchivePass_.clear();
                pruneLater();
                startNext();
            },
            Qt::QueuedConnection);
    });
}

void ThumbnailGenerator::deliver(quint64 generation, int index, const QImage &image, bool wrote)
{
    if (wrote) {
        wroteThumbnail();
    }
    if (generation == generation_) {
        Q_EMIT thumbnailReady(generation, index, image);
    }
}

void ThumbnailGenerator::wroteThumbnail()
{
    if (++writesSincePrune_ >= WritesBetweenPrunes) {
        pruneLater();
    }
}

void ThumbnailGenerator::pruneLater()
{
    if (pruneQueued_ || cache_.directory().isEmpty()) {
        return;
    }
    pruneQueued_ = true;
    writesSincePrune_ = 0;
    startBackgroundTask<int>(
        this, maintenancePool_,
        [cache = cache_, limit = cacheLimitBytes_] { return cache.prune(limit); },
        [this](int) { pruneQueued_ = false; });
}

bool ThumbnailGenerator::shutdown(int timeoutMilliseconds)
{
    cancellation_->store(true);
    cancellation_ = ketupaview::makeCancellationFlag();
    ++generation_;
    pages_.reset();
    wanted_.clear();
    running_.clear();
    waitingForArchivePass_.clear();
    QDeadlineTimer deadline(timeoutMilliseconds);
    const bool pages = pagePool_.waitForDone(deadline);
    return archivePool_.waitForDone(deadline) && pages &&
           maintenancePool_.waitForDone(deadline);
}

void ThumbnailGenerator::usage(std::function<void(ThumbnailDiskCache::Usage)> done)
{
    startBackgroundTask<ThumbnailDiskCache::Usage>(
        this, maintenancePool_, [cache = cache_] { return cache.usage(); }, std::move(done));
}

void ThumbnailGenerator::clear(std::function<void(int)> done)
{
    startBackgroundTask<int>(this, maintenancePool_, [cache = cache_] { return cache.clear(); },
                             std::move(done));
}

void ThumbnailGenerator::clearNow() const
{
    (void)cache_.clear();
}

} // namespace ketupaview::ui
