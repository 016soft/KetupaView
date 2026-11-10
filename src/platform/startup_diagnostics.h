#pragma once

namespace ketupaview::ui {

// Writes one block describing this run to the application log: version,
// Qt, operating system, display platform, and packaging details that
// decide which libraries are used (AppImage C++ runtime choice). Paths of
// the user's files are not included. Call once after ApplicationLog::install().
void logStartupDiagnostics();

} // namespace ketupaview::ui
