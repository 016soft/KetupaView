#pragma once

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

// Modal pickers; return an empty string when cancelled.
[[nodiscard]] QString askForImageFile(QWidget *parent, const QString &startDirectory,
                                      const QStringList &nameFilters);
[[nodiscard]] QString askForImageFolder(QWidget *parent, const QString &startDirectory);

} // namespace ketupaview::ui
