#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace ketupaview::archive {

// Passwords are process-local and never written to settings or disk.
// Submitted passwords are only shared after successful full-member validation.
void submitArchivePassword(const QString &archivePath, const QByteArray &password,
                           bool rememberUntilExit, bool tryOtherArchives);
[[nodiscard]] QList<QByteArray> archivePasswordCandidates(const QString &archivePath);
void archivePasswordVerified(const QString &archivePath, const QByteArray &password);
void archivePasswordRejected(const QString &archivePath, const QByteArray &password);
void forgetUnrememberedArchivePasswordsExcept(const QString &archivePath);
void clearArchivePasswords();

} // namespace ketupaview::archive
