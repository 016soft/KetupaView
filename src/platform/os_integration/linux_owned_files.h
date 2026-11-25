#pragma once

#include "integration_types.h"

#include <QByteArray>
#include <QFileDevice>
#include <QString>

// Files KetupaView writes into the user's XDG directories carry a first-line
// ownership header (owner = hash of the launcher path, sha256 of the body).
// Integration only rewrites or removes a file when that header proves it is
// ours and unmodified, so user edits and other installations are never
// touched. Also identifies the launcher (executable or AppImage) that owns
// the registrations.

namespace ketupaview::platform::linux_detail {

inline constexpr char ownershipPrefix[] = "# KetupaView-OS-Integration v1 sha256=";

// Stable identifier exported by Flatpak. Keep in sync with the CI manifest.
inline constexpr char flatpakApplicationId[] = "com.ketupaview.KetupaView";

inline constexpr auto ownershipComment = "# KetupaView OS integration: generated; do not edit";

QString launcherPath(const IntegrationOptions &options);

QString ownerIdentity(const IntegrationOptions &options);

QString ownerFromHeader(const QString &path);

QByteArray markOwned(const QByteArray &body, const QString &owner);

bool readOwnedFile(const QString &path, QString *owner, QByteArray *body, QString *error);

bool isOwnedAndUnmodified(const QString &path, const QString &owner, QString *error);

// True only when the file exists and is an unmodified file written by owner.
// Unlike isOwnedAndUnmodified, a missing file does not count.
bool existsOwnedAndUnmodified(const QString &path, const QString &owner);

bool writeOwned(const QString &path, const QByteArray &body, QFileDevice::Permissions permissions,
                const QString &owner, QString *error);

bool removeOwned(const QString &path, const QString &owner, QString *error);

} // namespace ketupaview::platform::linux_detail
