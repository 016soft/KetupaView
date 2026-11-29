#include "thumbnails_preferences_page.h"

#include "wrapped_note.h"

#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <utility>

ThumbnailsPreferencesPage::ThumbnailsPreferencesPage(
    const ketupaview::ViewerPreferences &preferences, ketupaview::ui::ThumbnailCacheAccess cache,
    QWidget *parent)
    : QWidget(parent)
    , cache_(std::move(cache))
{
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(createWrappedNote(
        tr("Navigate → Thumbnails… (T by default) shows the pages of the current folder or "
           "archive; click one to show it. Videos are shown with a placeholder instead of a "
           "thumbnail."),
        this));

    auto *cacheGroup = new QGroupBox(tr("Thumbnail cache"), this);
    auto *form = new QFormLayout(cacheGroup);
    form->setLabelAlignment(Qt::AlignLeft);
    cacheMode_ = new QComboBox(cacheGroup);
    cacheMode_->setObjectName(QStringLiteral("thumbnailCacheMode"));
    cacheMode_->addItem(tr("Until the cache limit is reached"),
                        static_cast<int>(ketupaview::ThumbnailCacheMode::KeepUntilLimit));
    cacheMode_->addItem(tr("Until KetupaView closes"),
                        static_cast<int>(ketupaview::ThumbnailCacheMode::ClearOnClose));
    form->addRow(tr("Keep thumbnails"), cacheMode_);
    cacheLimit_ = new QSpinBox(cacheGroup);
    cacheLimit_->setObjectName(QStringLiteral("thumbnailCacheLimitMiB"));
    cacheLimit_->setRange(ketupaview::MinimumThumbnailCacheLimitMiB,
                          ketupaview::MaximumThumbnailCacheLimitMiB);
    cacheLimit_->setSuffix(tr(" MiB"));
    form->addRow(tr("Cache limit"), cacheLimit_);
    form->addRow(createWrappedNote(
        tr("Saved thumbnails make a folder or archive open quickly the next time. This matters "
           "most for 7z and RAR archives, which are read once from start to end to make them. "
           "When the cache grows past its limit, the thumbnails viewed longest ago are removed. "
           "The file names do not show which files were viewed, but the thumbnails show the "
           "pages."),
        cacheGroup));
    if (!cache_.directory.isEmpty()) {
        auto *location = new QLabel(QDir::toNativeSeparators(cache_.directory), cacheGroup);
        location->setObjectName(QStringLiteral("thumbnailCacheLocation"));
        location->setTextInteractionFlags(Qt::TextSelectableByMouse);
        makeWrappedNote(location);
        form->addRow(tr("Location"), location);
    }
    usage_ = new QLabel(cacheGroup);
    usage_->setObjectName(QStringLiteral("thumbnailCacheUsage"));
    form->addRow(tr("In use"), usage_);
    clear_ = new QPushButton(tr("Clear thumbnails"), cacheGroup);
    clear_->setObjectName(QStringLiteral("clearThumbnailCache"));
    clear_->setEnabled(static_cast<bool>(cache_.clear));
    connect(clear_, &QPushButton::clicked, this, &ThumbnailsPreferencesPage::clearCache);
    form->addRow(clear_);
    layout->addWidget(cacheGroup);
    layout->addStretch(1);

    setPreferences(preferences);
    refreshUsage();
}

void ThumbnailsPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    cacheMode_->setCurrentIndex(
        cacheMode_->findData(static_cast<int>(preferences.thumbnailCache)));
    cacheLimit_->setValue(preferences.thumbnailCacheLimitMiB);
}

void ThumbnailsPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.thumbnailCache =
        static_cast<ketupaview::ThumbnailCacheMode>(cacheMode_->currentData().toInt());
    preferences.thumbnailCacheLimitMiB = cacheLimit_->value();
}

void ThumbnailsPreferencesPage::refreshUsage()
{
    if (!cache_.usage) {
        usage_->setText(tr("Not available"));
        return;
    }
    usage_->setText(tr("Counting…"));
    QPointer<ThumbnailsPreferencesPage> guard(this);
    cache_.usage([guard](qint64 bytes, int files) {
        if (guard) {
            guard->usage_->setText(tr("%1 in %n thumbnail(s)", nullptr, files)
                                       .arg(QLocale().formattedDataSize(bytes)));
        }
    });
}

void ThumbnailsPreferencesPage::clearCache()
{
    if (!cache_.clear) {
        return;
    }
    clear_->setEnabled(false);
    QPointer<ThumbnailsPreferencesPage> guard(this);
    cache_.clear([guard](int) {
        if (guard) {
            guard->clear_->setEnabled(true);
            guard->refreshUsage();
        }
    });
}
