#pragma once

#include "../image/loading_activity.h"

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QString>

#include <optional>

namespace ketupaview::ui {

// User-visible text and identities derived from the viewer's current state,
// kept free of widgets so they can be tested. Strings keep the "MainWindow"
// translation context so existing translations apply.

// Window title for the current file / archive member.
[[nodiscard]] QString viewerWindowTitle(const QString &currentPath,
                                        const QString &currentEntryPath,
                                        bool showImageInformation);

// Canvas tooltip describing the configured mouse behavior ("" when disabled).
[[nodiscard]] QString canvasToolTip(const ViewerPreferences &preferences);

// Warning shown over the canvas when an image cannot be opened.
[[nodiscard]] QString imageOpenFailureMessage(const QString &error, bool sizeLimitExceeded);

// Toast after previous/next collection opened a folder or archive.
[[nodiscard]] QString collectionOpenedMessage(const QString &collectionLocation,
                                              const QString &currentPath, bool archive);

// Loading indicator title for what the user is waiting for ("" for None).
[[nodiscard]] QString loadingActivityTitle(LoadingActivityKind kind);

// Identity of a displayed image for the canvas' scaled-image cache: the page,
// its source revision and the settings that change decoded pixels.
[[nodiscard]] QString imageDisplayCacheIdentity(const ImageReference &source,
                                                bool autoOrientation, int archiveLimitMiB);

// File to open after deleting the current one: the next (else previous) page
// of a folder, or the next (else previous) collection for an archive.
[[nodiscard]] QString pathAfterDeletion(bool deletingArchive, const ImageSequence &sequence,
                                        const std::optional<QString> &nextCollection,
                                        const std::optional<QString> &previousCollection);

} // namespace ketupaview::ui
