#include <ketupaview/archive/archive_password_session.h>

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>

#include <algorithm>

namespace ketupaview::archive {
namespace {

struct PasswordRecord final {
    QByteArray value;
    bool rememberUntilExit = false;
    bool tryOtherArchives = false;
};

struct Session final {
    QMutex mutex;
    QHash<QString, PasswordRecord> activeArchives;
    QList<PasswordRecord> remembered;
};

Session &session()
{
    static Session instance;
    return instance;
}

QString archiveKey(const QString &path)
{
    QString key = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#if defined(Q_OS_WIN)
    key = key.toCaseFolded();
#endif
    return key;
}

} // namespace

void submitArchivePassword(const QString &archivePath, const QByteArray &password,
                           bool rememberUntilExit, bool tryOtherArchives)
{
    if (password.isEmpty()) {
        return;
    }
    Session &state = session();
    QMutexLocker lock(&state.mutex);
    state.activeArchives.insert(archiveKey(archivePath),
                                {password, rememberUntilExit,
                                 rememberUntilExit && tryOtherArchives});
}

QList<QByteArray> archivePasswordCandidates(const QString &archivePath)
{
    Session &state = session();
    QMutexLocker lock(&state.mutex);
    QList<QByteArray> candidates;
    const auto local = state.activeArchives.constFind(archiveKey(archivePath));
    if (local != state.activeArchives.cend()) {
        candidates.append(local->value);
    }
    for (const PasswordRecord &record : state.remembered) {
        if (record.tryOtherArchives && !candidates.contains(record.value)) {
            candidates.append(record.value);
        }
    }
    return candidates;
}

void archivePasswordVerified(const QString &archivePath, const QByteArray &password)
{
    Session &state = session();
    QMutexLocker lock(&state.mutex);
    const QString key = archiveKey(archivePath);
    const auto local = state.activeArchives.constFind(key);
    if (local != state.activeArchives.cend() && local->value == password) {
        if (local->rememberUntilExit) {
            auto known = std::find_if(
                state.remembered.begin(), state.remembered.end(),
                [&password](const PasswordRecord &record) {
                    return record.value == password;
                });
            if (known == state.remembered.end()) {
                state.remembered.append(*local);
            } else if (local->tryOtherArchives) {
                known->tryOtherArchives = true;
            }
        }
        return;
    }
    const auto known = std::find_if(
        state.remembered.cbegin(), state.remembered.cend(),
        [&password](const PasswordRecord &record) {
            return record.value == password && record.tryOtherArchives;
        });
    if (known != state.remembered.cend()) {
        state.activeArchives.insert(key, *known);
    }
}

void archivePasswordRejected(const QString &archivePath, const QByteArray &password)
{
    Session &state = session();
    QMutexLocker lock(&state.mutex);
    auto local = state.activeArchives.find(archiveKey(archivePath));
    if (local != state.activeArchives.end() && local->value == password) {
        state.activeArchives.erase(local);
    }
    // A globally validated password can be wrong for a different archive.
}

void forgetUnrememberedArchivePasswordsExcept(const QString &archivePath)
{
    Session &state = session();
    QMutexLocker lock(&state.mutex);
    const QString current = archivePath.isEmpty() ? QString() : archiveKey(archivePath);
    for (auto it = state.activeArchives.begin(); it != state.activeArchives.end();) {
        if (!it->rememberUntilExit && it.key() != current) {
            it = state.activeArchives.erase(it);
        } else {
            ++it;
        }
    }
}

void clearArchivePasswords()
{
    Session &state = session();
    QMutexLocker lock(&state.mutex);
    state.activeArchives.clear();
    state.remembered.clear();
}

} // namespace ketupaview::archive
