#pragma once

#include "integration_types.h"

namespace ketupaview::platform {

[[nodiscard]] QVector<IntegrationState> inspectLinuxIntegrations(
    const IntegrationOptions &options);
[[nodiscard]] QVector<IntegrationResult> applyLinuxIntegrations(
    const IntegrationOptions &options, const QVector<IntegrationRequest> &requests);

// The base name of the desktop entry that represents this running copy, for
// QGuiApplication::desktopFileName (the Wayland app ID): the Flatpak ID, the
// AppImage's own "Open with" entry while it is registered, else the entry an
// AppImage manager made for it, else the native package's ketupaview.desktop,
// which is also the AppImage's embedded entry.
[[nodiscard]] QString linuxDesktopFileId(const IntegrationOptions &options);

} // namespace ketupaview::platform
