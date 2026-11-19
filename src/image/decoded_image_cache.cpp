#include "decoded_image_cache.h"

#include <algorithm>

namespace ketupaview::ui {

QString DecodedImageCache::key(const ImageReference &source, bool autoOrientation,
                               std::int64_t archiveLimitBytes)
{
    QString key = fromUtf8Path(source.cacheKey());
    key.append(QChar(0));
    key.append(autoOrientation ? QLatin1Char('1') : QLatin1Char('0'));
    key.append(QChar(0));
    key.append(QString::number(archiveLimitBytes));
    return key;
}

const DecodedImageCache::Entry *DecodedImageCache::object(const QString &key) const
{
    return images_.object(key);
}

void DecodedImageCache::insert(const QString &key, const QImage &image,
                               const CollectionRevision &revision, QSize reducedFrom)
{
    const qint64 costKiB = (image.sizeInBytes() + 1023) / 1024;
    if (costKiB > 0 && costKiB <= images_.maxCost()) {
        images_.insert(key, new Entry{image, revision, reducedFrom}, static_cast<int>(costKiB));
    } else {
        // A replacement too large to keep must not leave older pixels behind.
        images_.remove(key);
    }
}

void DecodedImageCache::remove(const QString &key)
{
    images_.remove(key);
}

void DecodedImageCache::retainOnly(const QSet<QString> &keys)
{
    const QList<QString> cached = images_.keys();
    for (const QString &key : cached) {
        if (!keys.contains(key)) {
            images_.remove(key);
        }
    }
}

void DecodedImageCache::setMaximumCostKiB(int costKiB)
{
    images_.setMaxCost(std::max(0, costKiB));
}

int DecodedImageCache::maximumCostKiB() const noexcept
{
    return images_.maxCost();
}

int DecodedImageCache::costKiB() const noexcept
{
    return images_.totalCost();
}

} // namespace ketupaview::ui
