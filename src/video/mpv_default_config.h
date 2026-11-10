#pragma once

#include <QString>

namespace ketupaview::ui {

// Creates `directory` with KetupaView's known-good mpv.conf and input.conf
// when they are missing. Existing files are never touched, so the user's
// edits survive updates. Returns false (with a warning) if writing failed.
bool ensureDefaultMpvConfig(const QString &directory);

} // namespace ketupaview::ui
