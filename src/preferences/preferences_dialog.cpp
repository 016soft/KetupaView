#include "preferences_dialog.h"

#include "diagnostics_preferences_page.h"
#include "general_preferences_page.h"
#include "image_processing_page.h"
#include "keyboard_bindings_page.h"
#include "media_controls_preferences_page.h"
#include "mouse_bindings_page.h"
#include "slideshow_preferences_page.h"
#include "os_integration_page.h"
#include "preferences_page_navigator.h"
#include "video_preferences_page.h"
#include "thumbnails_preferences_page.h"
#include "view_preferences_page.h"

#include <QDialogButtonBox>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

PreferencesDialog::PreferencesDialog(const ketupaview::ViewerPreferences &preferences,
                                     QWidget *parent, QString themeFile,
                                     QString logFilePath,
                                     RememberedPositionsAccess rememberedPositions,
                                     AutomaticUpdateChecksAccess updateChecks,
                                     ketupaview::ui::ThumbnailCacheAccess thumbnailCache)
    : QDialog(parent)
    , result_(preferences)
{
    setObjectName(QStringLiteral("ketupaviewPreferencesDialog"));
    setWindowTitle(tr("Preferences"));
    auto *layout = new QVBoxLayout(this);
    pages_ = new PreferencesPageNavigator(this);
    layout->addWidget(pages_);

    generalPage_ = new GeneralPreferencesPage(preferences, std::move(rememberedPositions),
                                              std::move(updateChecks), pages_);
    pages_->addPage(generalPage_, tr("General"));
    viewPage_ = new ViewPreferencesPage(preferences, themeFile, pages_);
    pages_->addPage(viewPage_, tr("View"));
    createMediaControlsPage(preferences);
    createSlideshowPage(preferences);
    createKeyboardPage();
    createMousePage();
    createImageProcessingPage(preferences);
    createVideoPage(preferences);
    createThumbnailsPage(preferences, std::move(thumbnailCache));
    // OS Integration stays last; it applies its changes on its own.
    createDiagnosticsPage(preferences, logFilePath);
    createOsIntegrationPage(preferences);

    buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *restore = buttons_->addButton(tr("Restore defaults"), QDialogButtonBox::ResetRole);
    connect(restore, &QPushButton::clicked, this, &PreferencesDialog::restoreDefaults);
    connect(buttons_, &QDialogButtonBox::accepted, this, &PreferencesDialog::acceptIfValid);
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons_);
    connect(osIntegrationPage_, &OsIntegrationPage::applyingChanged, buttons_,
            &QWidget::setDisabled);

    // A dialog opens on its parent's screen; Wayland gives no position, but
    // the screen's free area is known.
    const QScreen *screen = parent != nullptr ? parent->screen() : this->screen();
    if (screen != nullptr) {
        fitToAvailableArea(screen->availableGeometry().size());
    }
}

void PreferencesDialog::fitToAvailableArea(const QSize &availableArea)
{
    // The size used before pages could scroll; it stays the smallest
    // opening size wherever it fits.
    constexpr QSize DefaultSize(880, 560);
    // Room for the window frame and title bar, which a Wayland client cannot
    // measure before the window is shown, and for the desktop around it.
    const QSize limit = availableArea * 0.9;
    // Measure with the style applied: some styles (Windows 11) change
    // control sizes when they polish them, which otherwise happens at show.
    ensurePolished();
    layout()->activate();
    const QMargins margins = layout()->contentsMargins();
    const QSize buttons =
        findChild<QDialogButtonBox *>(QString(), Qt::FindDirectChildrenOnly)->sizeHint();
    const QSize pages = pages_->unscrolledSizeHint();
    const QSize natural(margins.left() + std::max(pages.width(), buttons.width()) + margins.right(),
                        margins.top() + pages.height() + layout()->spacing() + buttons.height() +
                            margins.bottom());
    resize(natural.expandedTo(DefaultSize).boundedTo(limit).expandedTo(minimumSizeHint()));
}

void PreferencesDialog::createOsIntegrationPage(const ketupaview::ViewerPreferences &preferences)
{
    osIntegrationPage_ = new OsIntegrationPage(preferences, pages_);
    pages_->addPage(osIntegrationPage_, tr("OS Integration"));
    // OS changes apply in the background. Meanwhile the dialog can neither be
    // accepted again nor closed (reject()); then it closes or shows the error.
    // Accepting validates again: other pages stayed editable meanwhile.
    connect(osIntegrationPage_, &OsIntegrationPage::changesApplied, this,
            &PreferencesDialog::acceptIfValid);
    connect(osIntegrationPage_, &OsIntegrationPage::needsAttention, this,
            [this] { pages_->setCurrentPage(osIntegrationPage_); });
}

void PreferencesDialog::reject()
{
    // Cancel, Escape, the close button: stay open to report a running apply.
    if (osIntegrationPage_ == nullptr || !osIntegrationPage_->isApplying()) {
        QDialog::reject();
    }
}

void PreferencesDialog::createDiagnosticsPage(const ketupaview::ViewerPreferences &preferences,
                                              const QString &logFilePath)
{
    diagnosticsPage_ = new DiagnosticsPreferencesPage(preferences, logFilePath, pages_);
    pages_->addPage(diagnosticsPage_, tr("Diagnostics"));
}

void PreferencesDialog::createMediaControlsPage(const ketupaview::ViewerPreferences &preferences)
{
    mediaControlsPage_ = new MediaControlsPreferencesPage(preferences, pages_);
    pages_->addPage(mediaControlsPage_, tr("Media Controls"));
}

void PreferencesDialog::createKeyboardPage()
{
    keyboardPage_ = new KeyboardBindingsPage(result_, pages_);
    pages_->addPage(keyboardPage_, tr("Keyboard"));
}

void PreferencesDialog::createSlideshowPage(const ketupaview::ViewerPreferences &preferences)
{
    slideshowPage_ = new SlideshowPreferencesPage(preferences, pages_);
    pages_->addPage(slideshowPage_, tr("Slideshow"));
}

void PreferencesDialog::createVideoPage(const ketupaview::ViewerPreferences &preferences)
{
    videoPage_ = new VideoPreferencesPage(preferences, pages_);
    pages_->addPage(videoPage_, tr("Video"));
}

void PreferencesDialog::createThumbnailsPage(const ketupaview::ViewerPreferences &preferences,
                                             ketupaview::ui::ThumbnailCacheAccess cache)
{
    thumbnailsPage_ = new ThumbnailsPreferencesPage(preferences, std::move(cache), pages_);
    pages_->addPage(thumbnailsPage_, tr("Thumbnails"));
}

void PreferencesDialog::createMousePage()
{
    mousePage_ = new MouseBindingsPage(result_, pages_);
    pages_->addPage(mousePage_, tr("Mouse"));
}

void PreferencesDialog::createImageProcessingPage(const ketupaview::ViewerPreferences &preferences)
{
    imageProcessingPage_ = new ImageProcessingPage(preferences, pages_);
    pages_->addPage(imageProcessingPage_, tr("Image Processing"));
}

ketupaview::ViewerPreferences PreferencesDialog::preferences() const
{
    return result_;
}

void PreferencesDialog::restoreDefaults()
{
    result_ = ketupaview::ViewerPreferences::defaults();
    generalPage_->restoreDefaults();
    viewPage_->setPreferences(result_);
    mediaControlsPage_->setPreferences(result_);
    imageProcessingPage_->setPreferences(result_);
    slideshowPage_->setPreferences(result_);
    keyboardPage_->setPreferences(result_);
    mousePage_->setPreferences(result_);
    videoPage_->setPreferences(result_);
    thumbnailsPage_->setPreferences(result_);
    diagnosticsPage_->setPreferences(result_);
    if (osIntegrationPage_ != nullptr) {
        osIntegrationPage_->setPreferences(result_);
    }
}

void PreferencesDialog::acceptIfValid()
{
    if (!keyboardPage_->validate()) {
        pages_->setCurrentPage(keyboardPage_);
        return;
    }
    // Applied in the background: changesApplied() accepts afterwards.
    if (osIntegrationPage_ != nullptr &&
        (osIntegrationPage_->isApplying() || osIntegrationPage_->startApplyingChanges())) {
        return;
    }
    ketupaview::ViewerPreferences updated = result_;
    generalPage_->applyTo(updated);
    viewPage_->applyTo(updated);
    mediaControlsPage_->applyTo(updated);
    imageProcessingPage_->applyTo(updated);
    slideshowPage_->applyTo(updated);
    keyboardPage_->applyTo(updated);
    mousePage_->applyTo(updated);
    videoPage_->applyTo(updated);
    thumbnailsPage_->applyTo(updated);
    diagnosticsPage_->applyTo(updated);
    if (osIntegrationPage_ != nullptr) {
        osIntegrationPage_->applyTo(updated);
    }
    result_ = std::move(updated);
    generalPage_->saveUpdateCheckChoice();
    accept();
}
