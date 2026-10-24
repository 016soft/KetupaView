#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <functional>

#include <QPalette>

class QWidget;

[[nodiscard]] bool verifyPreferencesDialogControls(
    const ketupaview::ViewerPreferences &preferences, QWidget *parent);
[[nodiscard]] bool verifyPreferencesDialogUsesApplicationTheme(
    const ketupaview::ViewerPreferences &preferences, QWidget *parent,
    const QPalette &expectedPalette);
[[nodiscard]] bool chooseAppearanceThroughPreferencesDialog(
    QWidget *parent, const std::function<void()> &openPreferences,
    ketupaview::AppearanceMode expectedSelection, ketupaview::AppearanceMode newSelection,
    bool accept);
