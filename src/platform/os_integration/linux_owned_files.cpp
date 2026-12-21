#include "linux_owned_files.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace ketupaview::platform::linux_detail {

QString launcherPath(const IntegrationOptions &options)
{
    const QFileInfo info(options.executablePath);
    if (!info.exists() || !info.isExecutable()) {
        return {};
    }
    return info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
}

QString ownerIdentity(const IntegrationOptions &options)
{
    // Flatpak deployments move during updates. Native and AppImage ownership
    // remains tied to the exact launcher path.
    const QByteArray identity = options.flatpak
        ? QByteArray("flatpak:") + QByteArray(flatpakApplicationId)
        : launcherPath(options).toUtf8();
    return QString::fromLatin1(
        QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex().left(16));
}

namespace {

// Where the ownership header line starts in `contents`, or -1. A script keeps
// its "#!" line first, so its header is on line 2; files written before that
// (and every non-script) have it on line 1.
qsizetype headerStart(const QByteArray &contents)
{
    if (contents.startsWith(ownershipPrefix)) {
        return 0;
    }
    if (contents.startsWith("#!")) {
        const qsizetype secondLine = contents.indexOf('\n') + 1;
        if (secondLine > 0 && contents.mid(secondLine).startsWith(ownershipPrefix)) {
            return secondLine;
        }
    }
    return -1;
}

} // namespace

QString ownerFromHeader(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QByteArray firstLines = file.readLine();
    if (firstLines.startsWith("#!")) {
        firstLines += file.readLine();
    }
    const qsizetype start = headerStart(firstLines);
    if (start < 0) {
        return {};
    }
    const QByteArray header = firstLines.mid(start);
    const QByteArray identity = header.mid(sizeof(ownershipPrefix) - 1).trimmed();
    const qsizetype separator = identity.indexOf(" owner=");
    return separator < 0 ? QString()
                          : QString::fromLatin1(identity.mid(separator + 7));
}

QByteArray markOwned(const QByteArray &body, const QString &owner)
{
    const QByteArray hash = QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex();
    const QByteArray header =
        QByteArray(ownershipPrefix) + hash + " owner=" + owner.toLatin1() + '\n';
    // execve() runs a script only when "#!" is its first line.
    const qsizetype secondLine = body.indexOf('\n') + 1;
    if (body.startsWith("#!") && secondLine > 0) {
        return body.left(secondLine) + header + body.mid(secondLine);
    }
    return header + body;
}

bool readOwnedFile(const QString &path, QString *owner, QByteArray *body, QString *error)
{
    QFile existing(path);
    if (!existing.exists()) {
        return true;
    }
    if (!existing.open(QIODevice::ReadOnly)) {
        *error = existing.errorString();
        return false;
    }
    const QByteArray contents = existing.readAll();
    const qsizetype start = headerStart(contents);
    const qsizetype newline = start < 0 ? -1 : contents.indexOf('\n', start);
    if (newline < 0) {
        *error = QCoreApplication::translate("OsIntegration", "A file with that name is not owned by KetupaView.");
        return false;
    }
    const qsizetype identityStart = start + qsizetype(sizeof(ownershipPrefix) - 1);
    const QByteArray identity = contents.mid(identityStart, newline - identityStart);
    const qsizetype separator = identity.indexOf(" owner=");
    if (separator < 0) {
        *error = QCoreApplication::translate("OsIntegration", "The KetupaView integration ownership marker is invalid.");
        return false;
    }
    const QByteArray expected = identity.left(separator);
    // The hash covers the file without its header line.
    const QByteArray fileBody = contents.left(start) + contents.mid(newline + 1);
    if (expected != QCryptographicHash::hash(fileBody, QCryptographicHash::Sha256).toHex()) {
        *error = QCoreApplication::translate("OsIntegration", "A KetupaView integration file was edited; it was left unchanged.");
        return false;
    }
    *owner = QString::fromLatin1(identity.mid(separator + 7));
    *body = fileBody;
    return true;
}

bool isOwnedAndUnmodified(const QString &path, const QString &owner, QString *error)
{
    if (!QFileInfo::exists(path)) {
        return true;
    }
    QString foundOwner;
    QByteArray body;
    if (!readOwnedFile(path, &foundOwner, &body, error)) {
        return false;
    }
    Q_UNUSED(body);
    if (foundOwner != owner) {
        *error = QCoreApplication::translate("OsIntegration", "This integration file belongs to a different KetupaView installation.");
        return false;
    }
    return true;
}

bool existsOwnedAndUnmodified(const QString &path, const QString &owner)
{
    QString ignored;
    return QFileInfo::exists(path) && isOwnedAndUnmodified(path, owner, &ignored);
}

OwnedFileState inspectOwnedFile(const QString &path, const QString &currentOwner)
{
    OwnedFileState state;
    if (!QFileInfo::exists(path)) {
        return state;
    }
    QString owner;
    if (!readOwnedFile(path, &owner, &state.body, &state.error)) {
        state.ownership = FileOwnership::Unverified;
        state.body.clear();
        return state;
    }
    state.ownership = owner == currentOwner ? FileOwnership::This
                                            : FileOwnership::OtherInstallation;
    return state;
}

namespace {

// Whether `path` may be overwritten or removed by `owner`.
bool mayReplace(const QString &path, const QString &owner, bool replaceOtherInstallation,
                QString *error)
{
    if (!replaceOtherInstallation) {
        return isOwnedAndUnmodified(path, owner, error);
    }
    const OwnedFileState state = inspectOwnedFile(path, owner);
    if (state.ownership == FileOwnership::Unverified) {
        *error = state.error;
        return false;
    }
    return true;
}

} // namespace

bool writeOwned(const QString &path, const QByteArray &body, QFileDevice::Permissions permissions,
                const QString &owner, QString *error, bool replaceOtherInstallation)
{
    if (!mayReplace(path, owner, replaceOtherInstallation, error)) {
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        *error = QCoreApplication::translate("OsIntegration", "Cannot create the user integration directory.");
        return false;
    }
    QSaveFile file(path);
    const QByteArray contents = markOwned(body, owner);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        *error = file.errorString();
        return false;
    }
#ifndef Q_OS_WIN
    if (!QFile::setPermissions(path, permissions)) {
        *error = QCoreApplication::translate("OsIntegration", "Cannot set integration file permissions.");
        return false;
    }
#else
    Q_UNUSED(permissions);
#endif
    return true;
}

bool removeOwned(const QString &path, const QString &owner, QString *error,
                 bool replaceOtherInstallation)
{
    if (!QFileInfo::exists(path)) {
        return true;
    }
    if (!mayReplace(path, owner, replaceOtherInstallation, error)) {
        return false;
    }
    if (!QFile::remove(path)) {
        *error = QCoreApplication::translate("OsIntegration", "Cannot remove the owned integration file.");
        return false;
    }
    return true;
}

} // namespace ketupaview::platform::linux_detail
