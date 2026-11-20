#pragma once

#include "image_source_catalog.h"

#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/image_sequence.h>

#include <QCache>
#include <QImage>
#include <QSet>
#include <QString>

#include <cstdint>

namespace ketupaview::ui {

// Cost-bounded (KiB) cache of decoded images (full resolution, or reduced for
// display, see DisplayDecodeTarget) shared by foreground loads
// and neighbor prefetch. A key identifies the page, the orientation setting
// and the archive size limit. Each entry also records the source revision it
// was decoded from: finding the current revision needs file system access,
// which the GUI thread must not wait for, so the owner shows a hit at once and
// checks the revision in the background (ImageLoadingController::requestImage).
class DecodedImageCache final {
public:
    struct Entry final {
        QImage image;
        CollectionRevision revision;
        // The full size of an image decoded smaller for display; invalid
        // for a full-resolution image.
        QSize reducedFrom;
    };

    [[nodiscard]] static QString key(const ImageReference &source, bool autoOrientation,
                                     std::int64_t archiveLimitBytes);

    [[nodiscard]] const Entry *object(const QString &key) const;
    // Images larger than the whole budget are not retained.
    void insert(const QString &key, const QImage &image, const CollectionRevision &revision,
                QSize reducedFrom = {});
    void remove(const QString &key);
    // Drops every entry whose key is not in `keys`.
    void retainOnly(const QSet<QString> &keys);

    void setMaximumCostKiB(int costKiB);
    [[nodiscard]] int maximumCostKiB() const noexcept;
    [[nodiscard]] int costKiB() const noexcept;

private:
    QCache<QString, Entry> images_{ketupaview::DefaultDecodedImageCacheBudgetKiB};
};

} // namespace ketupaview::ui
