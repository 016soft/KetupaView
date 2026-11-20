#include "image_processing_page.h"

#include <ketupaview/core/image_cache_budget.h>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QSpinBox>

ImageProcessingPage::ImageProcessingPage(const ketupaview::ViewerPreferences &preferences,
                                         QWidget *parent)
    : QWidget(parent)
    , values_(preferences)
{
    auto *imageForm = new QFormLayout(this);
    imageForm->setLabelAlignment(Qt::AlignLeft);
    autoOrientation_ = new QCheckBox(QCoreApplication::translate("PreferencesDialog", "Apply EXIF orientation automatically"), this);
    autoOrientation_->setChecked(preferences.autoOrientation);
    imageScalingMode_ = new QComboBox(this);
    imageScalingMode_->setObjectName(QStringLiteral("imageScalingMode"));
    imageScalingMode_->addItem(QCoreApplication::translate("PreferencesDialog", "Fast (nearest neighbor)"),
                               static_cast<int>(ketupaview::ImageScalingMode::Fast));
    imageScalingMode_->addItem(QCoreApplication::translate("PreferencesDialog", "Smooth"),
                               static_cast<int>(ketupaview::ImageScalingMode::Smooth));
    imageScalingMode_->addItem(QCoreApplication::translate("PreferencesDialog", "High quality"),
                               static_cast<int>(ketupaview::ImageScalingMode::HighQuality));
    imageScalingMode_->setCurrentIndex(
        imageScalingMode_->findData(static_cast<int>(preferences.imageScalingMode)));
    reducedDecoding_ = new QComboBox(this);
    reducedDecoding_->setObjectName(QStringLiteral("reducedDecoding"));
    reducedDecoding_->addItem(QCoreApplication::translate("PreferencesDialog", "Off (always full resolution)"),
                              static_cast<int>(ketupaview::ReducedDecoding::Off));
    reducedDecoding_->addItem(QCoreApplication::translate("PreferencesDialog", "Formats that decode smaller directly"),
                              static_cast<int>(ketupaview::ReducedDecoding::FastFormats));
    reducedDecoding_->addItem(QCoreApplication::translate("PreferencesDialog", "All formats"),
                              static_cast<int>(ketupaview::ReducedDecoding::AllFormats));
    reducedDecoding_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "Decode large images at the size the window shows them. This uses far less memory, so "
        "more pages fit in the cache, and JPEG and WebP images also decode faster. Other "
        "formats are decoded fully and reduced afterwards. The full resolution is loaded when "
        "you zoom in further or copy the image."));
    prefetchPagesAhead_ = new QSpinBox(this);
    prefetchPagesAhead_->setObjectName(QStringLiteral("prefetchPagesAhead"));
    prefetchPagesAhead_->setRange(0, ketupaview::MaximumPrefetchPagesAhead);
    prefetchPagesAhead_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Off"));
    prefetchPagesAhead_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "How many pages to load in advance in the direction you are reading, plus the "
        "previous page. Fewer are loaded when they would not fit in the prefetch memory."));
    prefetchThreads_ = new QSpinBox(this);
    prefetchThreads_->setObjectName(QStringLiteral("prefetchThreads"));
    prefetchThreads_->setRange(1, ketupaview::MaximumPrefetchThreads);
    prefetchThreads_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "Pages loaded in advance at the same time. More helps with many small images on a "
        "fast disk; on a slow disk or network share one or two are usually best."));
    prefetchMemoryPercent_ = new QSpinBox(this);
    prefetchMemoryPercent_->setObjectName(QStringLiteral("prefetchMemoryPercent"));
    prefetchMemoryPercent_->setRange(ketupaview::MinimumPrefetchMemoryPercent,
                                     ketupaview::MaximumPrefetchMemoryPercent);
    prefetchMemoryPercent_->setSuffix(QCoreApplication::translate("PreferencesDialog", "% of decoded image cache"));
    prefetchMemoryPercent_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "How much of the decoded image cache pages loaded in advance may fill, so that they "
        "do not push out the pages you have just seen."));
    pageTurnSettleMilliseconds_ = new QSpinBox(this);
    pageTurnSettleMilliseconds_->setObjectName(QStringLiteral("pageTurnSettleMilliseconds"));
    pageTurnSettleMilliseconds_->setRange(0, ketupaview::MaximumPageTurnSettleMilliseconds);
    pageTurnSettleMilliseconds_->setSingleStep(50);
    pageTurnSettleMilliseconds_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Off"));
    pageTurnSettleMilliseconds_->setSuffix(QCoreApplication::translate("PreferencesDialog", " ms"));
    pageTurnSettleMilliseconds_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "While you turn pages faster than they load (a spinning mouse wheel or a held key), "
        "the pages in between are skipped: the page counter moves at once, and a page is "
        "loaded only after turning pauses for this long. Pages already loaded still show "
        "immediately."));
    keepOnlyNearbyPages_ = new QCheckBox(
        QCoreApplication::translate("PreferencesDialog", "Keep only nearby pages in memory"), this);
    keepOnlyNearbyPages_->setObjectName(QStringLiteral("keepOnlyNearbyPages"));
    keepOnlyNearbyPages_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "Keep decoded only the current page, the pages loaded in advance and the two pages "
        "behind it. Off, every page you view stays in memory until the decoded image cache "
        "is full, so going back far is instant but memory use grows to the cache size."));
    releaseMemoryWhenMinimized_ = new QCheckBox(
        QCoreApplication::translate("PreferencesDialog", "Free memory while minimized"), this);
    releaseMemoryWhenMinimized_->setObjectName(QStringLiteral("releaseMemoryWhenMinimized"));
    releaseMemoryWhenMinimized_->setToolTip(QCoreApplication::translate(
        "PreferencesDialog",
        "When the window is minimized, release every cached image except the page on screen "
        "and return the memory to the system. The nearby pages load again when the window "
        "is restored."));
    connect(prefetchPagesAhead_, &QSpinBox::valueChanged, this, [this](int pages) {
        prefetchThreads_->setEnabled(pages > 0);
        prefetchMemoryPercent_->setEnabled(pages > 0);
    });
    archiveImageEntryLimitMiB_ = new QSpinBox(this);
    archiveImageEntryLimitMiB_->setObjectName(QStringLiteral("archiveImageEntryLimitMiB"));
    archiveImageEntryLimitMiB_->setRange(
        0, ketupaview::MaximumArchiveImageEntryLimitMiB);
    archiveImageEntryLimitMiB_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Unlimited"));
    archiveImageEntryLimitMiB_->setSuffix(QCoreApplication::translate("PreferencesDialog", " MiB"));
    archiveImageEntryLimitMiB_->setValue(preferences.archiveImageEntryLimitMiB);
    archiveImageEntryLimitMiB_->setToolTip(
        QCoreApplication::translate("PreferencesDialog", "Maximum uncompressed size of one image read from an archive. Unlimited may use "
           "substantial memory for very large entries."));
    advancedCacheSizeControls_ = new QCheckBox(
        QCoreApplication::translate("PreferencesDialog", "Enable advanced cache size controls"), this);
    advancedCacheSizeControls_->setObjectName(QStringLiteral("advancedCacheSizeControls"));
    advancedCacheSizeControls_->setChecked(preferences.advancedCacheSizeControls);
    advancedCacheSizeControls_->setToolTip(
        QCoreApplication::translate("PreferencesDialog", "Set each cache limit separately instead of dividing the overall cache budget."));
    overallCacheBudgetMiB_ = new QSpinBox(this);
    overallCacheBudgetMiB_->setObjectName(QStringLiteral("overallCacheBudgetMiB"));
    overallCacheBudgetMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    overallCacheBudgetMiB_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Disabled"));
    overallCacheBudgetMiB_->setSuffix(QCoreApplication::translate("PreferencesDialog", " MiB"));
    overallCacheBudgetMiB_->setValue(preferences.overallCacheBudgetMiB);
    overallCacheBudgetMiB_->setToolTip(
        QCoreApplication::translate("PreferencesDialog", "Combined budget for decoded images, scaled images, and folder/archive listings. "
           "This does not limit temporary decoding memory or the image and scaled frame currently "
           "being viewed."));
    const auto allocations = ketupaview::imageCacheAllocationsMiBForOverallBudget(
        preferences.overallCacheBudgetMiB);
    decodedImageCacheMiB_ = new QSpinBox(this);
    decodedImageCacheMiB_->setObjectName(QStringLiteral("decodedImageCacheMiB"));
    decodedImageCacheMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    decodedImageCacheMiB_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Disabled"));
    decodedImageCacheMiB_->setSuffix(QCoreApplication::translate("PreferencesDialog", " MiB"));
    decodedImageCacheMiB_->setToolTip(QCoreApplication::translate("PreferencesDialog", "Maximum retained decoded image pixel data."));
    decodedImageCacheMiB_->setValue(preferences.advancedCacheSizeControls
                                        ? preferences.decodedImageCacheMiB
                                        : allocations.decodedImages);
    scaledImageCacheMiB_ = new QSpinBox(this);
    scaledImageCacheMiB_->setObjectName(QStringLiteral("scaledImageCacheMiB"));
    scaledImageCacheMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    scaledImageCacheMiB_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Disabled"));
    scaledImageCacheMiB_->setSuffix(QCoreApplication::translate("PreferencesDialog", " MiB"));
    scaledImageCacheMiB_->setToolTip(QCoreApplication::translate("PreferencesDialog", "Maximum retained high-quality scaled image data."));
    scaledImageCacheMiB_->setValue(preferences.advancedCacheSizeControls
                                       ? preferences.scaledImageCacheMiB
                                       : allocations.scaledImages);
    collectionListingCacheMiB_ = new QSpinBox(this);
    collectionListingCacheMiB_->setObjectName(QStringLiteral("collectionListingCacheMiB"));
    collectionListingCacheMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    collectionListingCacheMiB_->setSpecialValueText(QCoreApplication::translate("PreferencesDialog", "Disabled"));
    collectionListingCacheMiB_->setSuffix(QCoreApplication::translate("PreferencesDialog", " MiB"));
    collectionListingCacheMiB_->setToolTip(
        QCoreApplication::translate("PreferencesDialog", "Estimated maximum retained folder and archive image listings."));
    collectionListingCacheMiB_->setValue(preferences.advancedCacheSizeControls
                                             ? preferences.collectionListingCacheMiB
                                             : allocations.collectionListings);
    connect(advancedCacheSizeControls_, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!enabled) {
            // Save manual values before the disabled fields start showing the
            // allocation derived from the overall budget.
            values_.decodedImageCacheMiB = decodedImageCacheMiB_->value();
            values_.scaledImageCacheMiB = scaledImageCacheMiB_->value();
            values_.collectionListingCacheMiB = collectionListingCacheMiB_->value();
            const auto allocations = ketupaview::imageCacheAllocationsMiBForOverallBudget(
                overallCacheBudgetMiB_->value());
            decodedImageCacheMiB_->setValue(allocations.decodedImages);
            scaledImageCacheMiB_->setValue(allocations.scaledImages);
            collectionListingCacheMiB_->setValue(allocations.collectionListings);
        } else {
            decodedImageCacheMiB_->setValue(values_.decodedImageCacheMiB);
            scaledImageCacheMiB_->setValue(values_.scaledImageCacheMiB);
            collectionListingCacheMiB_->setValue(values_.collectionListingCacheMiB);
        }
        updateCacheBudgetControls();
    });
    connect(overallCacheBudgetMiB_, &QSpinBox::valueChanged, this, [this](int) {
        if (!advancedCacheSizeControls_->isChecked()) {
            const auto updated = ketupaview::imageCacheAllocationsMiBForOverallBudget(
                overallCacheBudgetMiB_->value());
            decodedImageCacheMiB_->setValue(updated.decodedImages);
            scaledImageCacheMiB_->setValue(updated.scaledImages);
            collectionListingCacheMiB_->setValue(updated.collectionListings);
        }
    });
    imageForm->addRow(autoOrientation_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Image scaling"), imageScalingMode_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Decode at window size"), reducedDecoding_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Pages to load in advance"), prefetchPagesAhead_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Advance loading threads"), prefetchThreads_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Advance loading memory"), prefetchMemoryPercent_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Skip pages while turning quickly"), pageTurnSettleMilliseconds_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Maximum archive image size"), archiveImageEntryLimitMiB_);
    imageForm->addRow(keepOnlyNearbyPages_);
    imageForm->addRow(releaseMemoryWhenMinimized_);
    imageForm->addRow(advancedCacheSizeControls_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Overall cache budget"), overallCacheBudgetMiB_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Decoded image cache"), decodedImageCacheMiB_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Scaled image cache"), scaledImageCacheMiB_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Folder/archive listing cache"), collectionListingCacheMiB_);
    setLoadingValues(preferences);
    updateCacheBudgetControls();
}

void ImageProcessingPage::setLoadingValues(const ketupaview::ViewerPreferences &preferences)
{
    reducedDecoding_->setCurrentIndex(
        reducedDecoding_->findData(static_cast<int>(preferences.reducedDecoding)));
    prefetchPagesAhead_->setValue(preferences.prefetchPagesAhead);
    prefetchThreads_->setValue(preferences.prefetchThreads);
    prefetchMemoryPercent_->setValue(preferences.prefetchMemoryPercent);
    pageTurnSettleMilliseconds_->setValue(preferences.pageTurnSettleMilliseconds);
    keepOnlyNearbyPages_->setChecked(preferences.keepOnlyNearbyPages);
    releaseMemoryWhenMinimized_->setChecked(preferences.releaseMemoryWhenMinimized);
    prefetchThreads_->setEnabled(preferences.prefetchPagesAhead > 0);
    prefetchMemoryPercent_->setEnabled(preferences.prefetchPagesAhead > 0);
}

void ImageProcessingPage::updateCacheBudgetControls()
{
    const bool advanced = advancedCacheSizeControls_->isChecked();
    overallCacheBudgetMiB_->setEnabled(!advanced);
    decodedImageCacheMiB_->setEnabled(advanced);
    scaledImageCacheMiB_->setEnabled(advanced);
    collectionListingCacheMiB_->setEnabled(advanced);
}

void ImageProcessingPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    values_ = preferences;
    autoOrientation_->setChecked(values_.autoOrientation);
    imageScalingMode_->setCurrentIndex(
        imageScalingMode_->findData(static_cast<int>(values_.imageScalingMode)));
    setLoadingValues(values_);
    archiveImageEntryLimitMiB_->setValue(values_.archiveImageEntryLimitMiB);
    overallCacheBudgetMiB_->setValue(values_.overallCacheBudgetMiB);
    decodedImageCacheMiB_->setValue(values_.decodedImageCacheMiB);
    scaledImageCacheMiB_->setValue(values_.scaledImageCacheMiB);
    collectionListingCacheMiB_->setValue(values_.collectionListingCacheMiB);
    advancedCacheSizeControls_->setChecked(values_.advancedCacheSizeControls);
    if (!values_.advancedCacheSizeControls) {
        const auto allocations = ketupaview::imageCacheAllocationsMiBForOverallBudget(
            values_.overallCacheBudgetMiB);
        decodedImageCacheMiB_->setValue(allocations.decodedImages);
        scaledImageCacheMiB_->setValue(allocations.scaledImages);
        collectionListingCacheMiB_->setValue(allocations.collectionListings);
    }
    updateCacheBudgetControls();
    overallCacheBudgetMiB_->setValue(values_.overallCacheBudgetMiB);
}

void ImageProcessingPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    // While advanced controls are off, the manual per-cache values stashed in
    // values_ (not the derived values on screen) are the ones kept.
    preferences.decodedImageCacheMiB = values_.decodedImageCacheMiB;
    preferences.scaledImageCacheMiB = values_.scaledImageCacheMiB;
    preferences.collectionListingCacheMiB = values_.collectionListingCacheMiB;
    preferences.autoOrientation = autoOrientation_->isChecked();
    preferences.imageScalingMode = static_cast<ketupaview::ImageScalingMode>(
        imageScalingMode_->currentData().toInt());
    preferences.reducedDecoding = static_cast<ketupaview::ReducedDecoding>(
        reducedDecoding_->currentData().toInt());
    preferences.prefetchPagesAhead = prefetchPagesAhead_->value();
    preferences.prefetchThreads = prefetchThreads_->value();
    preferences.prefetchMemoryPercent = prefetchMemoryPercent_->value();
    preferences.pageTurnSettleMilliseconds = pageTurnSettleMilliseconds_->value();
    preferences.keepOnlyNearbyPages = keepOnlyNearbyPages_->isChecked();
    preferences.releaseMemoryWhenMinimized = releaseMemoryWhenMinimized_->isChecked();
    preferences.archiveImageEntryLimitMiB = archiveImageEntryLimitMiB_->value();
    preferences.advancedCacheSizeControls = advancedCacheSizeControls_->isChecked();
    preferences.overallCacheBudgetMiB = overallCacheBudgetMiB_->value();
    if (preferences.advancedCacheSizeControls) {
        preferences.decodedImageCacheMiB = decodedImageCacheMiB_->value();
        preferences.scaledImageCacheMiB = scaledImageCacheMiB_->value();
        preferences.collectionListingCacheMiB = collectionListingCacheMiB_->value();
    }
    preferences.overallCacheBudgetMiB = overallCacheBudgetMiB_->value();
}
