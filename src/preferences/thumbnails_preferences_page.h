#pragma once

#include "thumbnails/thumbnail_cache_access.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

// Preferences → Thumbnails: the thumbnail overview's disk cache, which is
// kept until it reaches its size limit (the default) or cleared when
// KetupaView closes, with what it holds now and a button that empties it.
class ThumbnailsPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    ThumbnailsPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                              ketupaview::ui::ThumbnailCacheAccess cache,
                              QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void refreshUsage();
    void clearCache();

    ketupaview::ui::ThumbnailCacheAccess cache_;
    QComboBox *cacheMode_ = nullptr;
    QSpinBox *cacheLimit_ = nullptr;
    QLabel *usage_ = nullptr;
    QPushButton *clear_ = nullptr;
};
