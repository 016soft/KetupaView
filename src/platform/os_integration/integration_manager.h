#pragma once

#include "integration_types.h"

namespace ketupaview::platform {

class IntegrationManager final {
public:
    explicit IntegrationManager(IntegrationOptions options = {});

    [[nodiscard]] QVector<IntegrationState> inspect() const;
    [[nodiscard]] QVector<IntegrationResult> apply(
        const QVector<IntegrationRequest> &requests) const;
    // The desktop entry base name for QGuiApplication::desktopFileName, which
    // Wayland compositors match as the app ID. Empty on Windows.
    [[nodiscard]] QString desktopFileId() const;
    // For a selection opened from KetupaView's Nautilus script (started with
    // --context-menu): Nautilus shows the script for every item, so this is
    // the explanation when the item's context-menu group is turned off, and
    // empty when it may be opened.
    [[nodiscard]] QString contextMenuNotice(const QString &path) const;
    [[nodiscard]] static QString statusName(IntegrationStatus status);

private:
    IntegrationOptions options_;
};

} // namespace ketupaview::platform
