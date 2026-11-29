#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QSettings>
#include <QString>

// The stored spellings of the enumerated preferences and how they are read
// back. An unknown or missing value reads as the default, so a settings file
// written by a newer version still loads.

namespace ketupaview {

[[nodiscard]] QString boundaryName(NavigationBoundary boundary);
[[nodiscard]] NavigationBoundary readBoundary(const QSettings &settings, const QString &key,
                                              NavigationBoundary fallback);
[[nodiscard]] QString escapeBehaviorName(EscapeBehavior behavior);
[[nodiscard]] EscapeBehavior readEscapeBehavior(const QSettings &settings);
[[nodiscard]] QString filePickerName(FilePickerMode mode);
[[nodiscard]] FilePickerMode readFilePicker(const QSettings &settings);
[[nodiscard]] QString thumbnailCacheModeName(ThumbnailCacheMode mode);
[[nodiscard]] ThumbnailCacheMode readThumbnailCacheMode(const QSettings &settings);

} // namespace ketupaview
