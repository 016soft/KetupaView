#pragma once

#include <ketupaview/core/viewer_preferences.h>

class QApplication;
class PreferencesDialog;

namespace preferences_test {

void printThemeDiagnostics(ketupaview::AppearanceMode mode, QApplication &app,
                           PreferencesDialog &dialog);

} // namespace preferences_test
