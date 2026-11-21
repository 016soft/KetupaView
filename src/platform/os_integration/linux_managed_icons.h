#pragma once

#include "integration_types.h"

#include <QByteArray>
#include <QString>
#include <QVector>

#include <array>

// The hicolor PNG icons installed for the AppImage "Open with" entry and the
// Dolphin context menu. All sizes are preflighted before any is written, and
// an icon is only replaced when it is ours: the current or a known legacy
// copy, or any icon of that name while its integration entry is owned.

namespace ketupaview::platform::linux_detail {

QString contextMenuIconName(const IntegrationOptions &options);

// The same pre-rendered Linux icons are already shipped with native packages.
// Reuse their exact PNG bytes in AppImage Open With and Dolphin integrations.
inline constexpr std::array<int, 11> iconSizes = {
    16, 22, 24, 32, 48, 64, 96, 128, 256, 512, 1024
};

struct ManagedIconTarget {
    QString path;
    QByteArray png;
    bool exists = false;
    bool upToDate = false;
};

QString hicolorIconPath(const IntegrationOptions &options, const QString &name, int size);

// entryOwned: the integration entry that uses this icon name exists and is
// an unmodified file of ours. The name embeds our owner hash, so any icon of
// that name is then one KetupaView wrote, possibly with older artwork, and may
// be replaced or removed. Without it, only known icon bytes are accepted.
bool prepareManagedIcons(const IntegrationOptions &options, const QString &name,
                         bool entryOwned, QVector<ManagedIconTarget> *targets, QString *error);

bool applyManagedIcons(const QVector<ManagedIconTarget> &targets, bool install,
                       QString *error, QVector<QString> *createdPaths = nullptr);

// entryOwned: an owned, unmodified Dolphin service menu or Nautilus script
// of this installation exists (see prepareManagedIcons).
bool ensureContextMenuIcon(const IntegrationOptions &options, bool entryOwned, QString *error);

bool removeContextMenuIcon(const IntegrationOptions &options, bool entryOwned, QString *error);

} // namespace ketupaview::platform::linux_detail
