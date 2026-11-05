#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

#include <vector>

class QKeySequenceEdit;
class QLabel;
class QTableWidget;

// Preferences "Keyboard" tab: one shortcut editor per keyboard command (in
// keyboardCommandIds() order) and duplicate-shortcut validation. Strings use
// the "PreferencesDialog" translation context.
class KeyboardBindingsPage final : public QWidget {
    Q_OBJECT

public:
    explicit KeyboardBindingsPage(const ketupaview::ViewerPreferences &preferences,
                                  QWidget *parent = nullptr);

    // Reloads every editor and clears a previous conflict message.
    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    // False (and shows the conflict) when a shortcut is assigned twice.
    [[nodiscard]] bool validate();
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void populate(const ketupaview::ViewerPreferences &preferences);

    QTableWidget *table_ = nullptr;
    QLabel *conflict_ = nullptr;
    std::vector<QString> commandIds_;
    std::vector<QKeySequenceEdit *> editors_;
};
