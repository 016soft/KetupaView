#pragma once

#include "image_source_catalog.h"

#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/image_sequence.h>

#include <QCache>
#include <QImage>
#include <QString>

#include <cstdint>

namespace ketupaview::ui {

// Cost-bounded (KiB) cache of fully decoded images shared by foreground loads
// and neighbor prefetch. A key identifies the page, the orientation setting,
// the source revision and the archive size limit, so a changed file or limit
// never reuses stale pixels.
class DecodedImageCache final {
public:
    [[nodiscard]] static QString key(const ImageReference &source, bool autoOrientation,
                                     std::int64_t archiveLimitBytes,
                                     const CollectionRevision &revision);

    [[nodiscard]] QImage *object(const QString &key) const;
    // Images larger than the whole budget are not retained.
    void insert(const QString &key, const QImage &image);

    void setMaximumCostKiB(int costKiB);
    [[nodiscard]] int maximumCostKiB() const noexcept;
    [[nodiscard]] int costKiB() const noexcept;

private:
    QCache<QString, QImage> images_{ketupaview::DefaultDecodedImageCacheBudgetKiB};
};

} // namespace ketupaview::ui
