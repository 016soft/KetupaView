#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

class QCheckBox;
class QComboBox;
class QSpinBox;

// Preferences "Image Processing" tab: EXIF orientation, scaling mode,
// decoding at window size, neighbor prefetch, the archive image size limit,
// the cache budgets and when cached images are released. With advanced cache
// controls off, the per-cache fields show the split derived from the overall
// budget while the user's manual values are stashed and restored when the
// controls are re-enabled. Strings use the "PreferencesDialog" context.
class ImageProcessingPage final : public QWidget {
    Q_OBJECT

public:
    explicit ImageProcessingPage(const ketupaview::ViewerPreferences &preferences,
                                 QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void updateCacheBudgetControls();
    void setLoadingValues(const ketupaview::ViewerPreferences &preferences);

    // Holds the manual per-cache values while advanced controls are off.
    ketupaview::ViewerPreferences values_;
    QCheckBox *autoOrientation_ = nullptr;
    QComboBox *imageScalingMode_ = nullptr;
    QComboBox *reducedDecoding_ = nullptr;
    QSpinBox *prefetchPagesAhead_ = nullptr;
    QSpinBox *prefetchThreads_ = nullptr;
    QSpinBox *prefetchMemoryPercent_ = nullptr;
    QSpinBox *pageTurnSettleMilliseconds_ = nullptr;
    QCheckBox *keepOnlyNearbyPages_ = nullptr;
    QCheckBox *releaseMemoryWhenMinimized_ = nullptr;
    QSpinBox *archiveImageEntryLimitMiB_ = nullptr;
    QCheckBox *advancedCacheSizeControls_ = nullptr;
    QSpinBox *overallCacheBudgetMiB_ = nullptr;
    QSpinBox *decodedImageCacheMiB_ = nullptr;
    QSpinBox *scaledImageCacheMiB_ = nullptr;
    QSpinBox *collectionListingCacheMiB_ = nullptr;
};
