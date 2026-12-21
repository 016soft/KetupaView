#pragma once

#include "integration_types.h"

#include <QByteArray>
#include <QFileDevice>
#include <QString>

// Files KetupaView writes into the user's XDG directories carry a first-line
// ownership header (owner = hash of the launcher path, sha256 of the body).
// Integration only rewrites or removes a file when that header proves it is
// an unmodified KetupaView file, so user edits are never touched. A file of
// another KetupaView installation is replaced only on an explicit handover
// (the shared context-menu files). Also identifies the launcher (executable
// or AppImage) that owns the registrations.

namespace ketupaview::platform::linux_detail {

inline constexpr char ownershipPrefix[] = "# KetupaView-OS-Integration v1 sha256=";

// Stable identifier exported by Flatpak. Keep in sync with the CI manifest.
inline constexpr char flatpakApplicationId[] = "com.ketupaview.KetupaView";

inline constexpr auto ownershipComment = "# KetupaView OS integration: generated; do not edit";

QString launcherPath(const IntegrationOptions &options);

QString ownerIdentity(const IntegrationOptions &options);

QString ownerFromHeader(const QString &path);

// `body` with the ownership header as its first line, or as its second line
// after a script's "#!" line. readOwnedFile() and ownerFromHeader() accept
// both places, so scripts written with the header first still read back.
QByteArray markOwned(const QByteArray &body, const QString &owner);

bool readOwnedFile(const QString &path, QString *owner, QByteArray *body, QString *error);

bool isOwnedAndUnmodified(const QString &path, const QString &owner, QString *error);

// True only when the file exists and is an unmodified file written by owner.
// Unlike isOwnedAndUnmodified, a missing file does not count.
bool existsOwnedAndUnmodified(const QString &path, const QString &owner);

// Who wrote an existing integration file.
enum class FileOwnership {
    Missing,
    This,              // Unmodified, written by this installation.
    OtherInstallation, // Unmodified, written by another KetupaView installation.
    Unverified,        // Edited, unreadable, or not a KetupaView file.
};

struct OwnedFileState final {
    FileOwnership ownership = FileOwnership::Missing;
    QByteArray body;  // Without the header; set for This and OtherInstallation.
    QString error;    // Why an Unverified file cannot be used.
};

OwnedFileState inspectOwnedFile(const QString &path, const QString &currentOwner);

// With `replaceOtherInstallation`, an unmodified file of another KetupaView
// installation may also be replaced or removed (a handover); edited and
// foreign files are still refused.
bool writeOwned(const QString &path, const QByteArray &body, QFileDevice::Permissions permissions,
                const QString &owner, QString *error, bool replaceOtherInstallation = false);

bool removeOwned(const QString &path, const QString &owner, QString *error,
                 bool replaceOtherInstallation = false);

} // namespace ketupaview::platform::linux_detail
