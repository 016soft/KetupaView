#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

#include <utility>
#include <vector>

class QCheckBox;

class SlideshowPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    explicit SlideshowPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                      QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    QCheckBox *repeat_ = nullptr;
    QCheckBox *random_ = nullptr;
    std::vector<std::pair<int, QCheckBox *>> intervalEditors_;
};
