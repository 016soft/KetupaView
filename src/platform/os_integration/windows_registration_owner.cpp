#include "windows_registration_owner.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>

namespace ketupaview::platform::windows_detail {

QString ownerValueName()
{
    return QStringLiteral("KetupaViewOwner");
}

QString normalizedExecutable(const QString &executablePath)
{
    const QFileInfo info(executablePath);
    return QDir::toNativeSeparators(info.canonicalFilePath().isEmpty()
                                        ? info.absoluteFilePath()
                                        : info.canonicalFilePath());
}

QString executableId(const QString &executablePath)
{
    // Windows paths are case-insensitive: one executable, one id.
    return QString::fromLatin1(
        QCryptographicHash::hash(normalizedExecutable(executablePath).toCaseFolded().toUtf8(),
                                 QCryptographicHash::Sha256)
            .toHex()
            .left(16));
}

} // namespace ketupaview::platform::windows_detail
