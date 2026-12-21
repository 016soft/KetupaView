#pragma once

#include "automatic_update_checks.h"
#include "remembered_positions_controls.h"

#include "core/viewer_preferences.h"

#include <QWidget>

class QCheckBox;
class QComboBox;

// Preferences → General: remembering the last directory and reading
// positions, keeping the window on top, the language, the Escape key, what
// happens at the first/last image, archive page and collection, and, for
// packages that update themselves, the automatic update check.
class GeneralPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    // `rememberedPositions` lets the page count and forget the remembered
    // reading positions. `updateChecks`, when available, adds the automatic
    // update check option; saveUpdateCheckChoice() stores it.
    GeneralPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                           RememberedPositionsAccess rememberedPositions,
                           AutomaticUpdateChecksAccess updateChecks,
                           QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;
    // Shows the default preferences and turns automatic update checks on.
    void restoreDefaults();
    // The update check setting belongs to the updater, not to
    // ViewerPreferences: written only when the dialog is accepted.
    void saveUpdateCheckChoice() const;

private:
    AutomaticUpdateChecksAccess updateChecks_;
    QCheckBox *rememberDirectory_ = nullptr;
    QCheckBox *rememberCollectionPosition_ = nullptr;
    RememberedPositionsControls *rememberedPositions_ = nullptr;
    QCheckBox *alwaysOnTop_ = nullptr;
    QCheckBox *automaticUpdateChecks_ = nullptr;
    QComboBox *language_ = nullptr;
    QComboBox *escapeBehavior_ = nullptr;
    QComboBox *folderPageBoundary_ = nullptr;
    QComboBox *archivePageBoundary_ = nullptr;
    QComboBox *collectionBoundary_ = nullptr;
};
