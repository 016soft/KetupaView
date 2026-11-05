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
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Maximum archive image size"), archiveImageEntryLimitMiB_);
    imageForm->addRow(advancedCacheSizeControls_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Overall cache budget"), overallCacheBudgetMiB_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Decoded image cache"), decodedImageCacheMiB_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Scaled image cache"), scaledImageCacheMiB_);
    imageForm->addRow(QCoreApplication::translate("PreferencesDialog", "Folder/archive listing cache"), collectionListingCacheMiB_);
    updateCacheBudgetControls();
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
