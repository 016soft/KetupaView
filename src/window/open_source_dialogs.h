#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QString>
#include <QStringList>

class QWidget;

namespace ketupaview::ui {

// File-picker side of "Open image" and "Open folder". Strings keep the
// "MainWindow" translation context so existing translations apply.

// Name filters for the Open dialog: all supported (images, videos, and
// archives when the archive backend is available), images only, videos only
// (when video playback is on), then archives. Video extensions that also
// appear in `imageExtensions` are listed under videos only.
[[nodiscard]] QStringList imageOpenNameFilters(const QStringList &imageExtensions,
                                               const QStringList &videoExtensions,
                                               bool archivesAvailable);

// Folder to start a picker in: the current source's folder, else the last
// browsed directory.
[[nodiscard]] QString openDialogStartDirectory(const QString &currentPath,
                                               const QString &lastDirectory);

// Whether a picker preference means Qt's built-in dialog. Automatic follows
// `automaticChoosesBuiltIn` (see platform::fileDialogsNeedBuiltInPicker).
[[nodiscard]] bool usesBuiltInFilePicker(ketupaview::FilePickerMode mode,
                                         bool automaticChoosesBuiltIn);
// The same for this process: on Linux the preference applies (Automatic
// probes the portal once, inside a Flatpak); elsewhere always the native one.
[[nodiscard]] bool usesBuiltInFilePicker(ketupaview::FilePickerMode mode);

// Modal pickers; return an empty string when cancelled.
[[nodiscard]] QString askForImageFile(QWidget *parent, const QString &startDirectory,
                                      const QStringList &nameFilters,
                                      ketupaview::FilePickerMode picker);
[[nodiscard]] QString askForImageFolder(QWidget *parent, const QString &startDirectory,
                                        ketupaview::FilePickerMode picker);

} // namespace ketupaview::ui
