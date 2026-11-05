#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QList>
#include <QWidget>

#include <vector>

class QComboBox;
class QTableWidget;

// Preferences "Mouse" tab: one action chooser per configurable mouse input.
// Strings use the "PreferencesDialog" translation context.
class MouseBindingsPage final : public QWidget {
    Q_OBJECT

public:
    explicit MouseBindingsPage(const ketupaview::ViewerPreferences &preferences,
                               QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

    // Configurable inputs in row order.
    [[nodiscard]] static QList<ketupaview::MouseInput> inputs();

private:
    QTableWidget *table_ = nullptr;
    std::vector<QComboBox *> editors_;
};
