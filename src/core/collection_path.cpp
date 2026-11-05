#include <ketupaview/core/collection_path.h>

#include <QDir>

namespace ketupaview {

QString normalizedCollectionPath(const QString &path)
{
    QString normalized = QDir::cleanPath(QDir::fromNativeSeparators(path));
#if defined(Q_OS_WIN)
    normalized = normalized.toCaseFolded();
#endif
    return normalized;
}

} // namespace ketupaview
