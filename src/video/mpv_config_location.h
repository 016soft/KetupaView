#pragma once

#include <QString>

namespace ketupaview::ui {

// Where the embedded player's mpv configuration lives.
//
// By default KetupaView uses its own "mpv" folder next to its settings file,
// filled with a known-good configuration on first use (see
// mpv_default_config.h). The user may edit that folder or select any other
// one, such as mpv's standard folder.

// KetupaView's own mpv folder for the given settings file.
[[nodiscard]] QString ketupaViewMpvConfigDirectory(const QString &settingsFilePath);

// mpv's standard per-user folder: $XDG_CONFIG_HOME/mpv (~/.config/mpv) on
// Linux and macOS, %APPDATA%\mpv on Windows.
[[nodiscard]] QString standardMpvConfigDirectory();

// The configured folder as a clean absolute path, or `defaultDirectory` when
// none is configured.
[[nodiscard]] QString effectiveMpvConfigDirectory(const QString &configured,
                                                  const QString &defaultDirectory);

} // namespace ketupaview::ui
