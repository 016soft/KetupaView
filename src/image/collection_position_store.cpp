#include "collection_position_store.h"

#include <ketupaview/core/collection_path.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ketupaview::ui {
namespace {

constexpr double MaximumExactJsonInteger = 9007199254740991.0;
// The file holds the full collection path (to detect digest collisions), so
// it must fit long non-ASCII paths. write() enforces the same bound, so a
// written position can always be read back.
constexpr qint64 MaximumStateFileBytes = 64 * 1024;

QString fullCollectionPath(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath()));
}

QString normalizedAbsoluteCollectionPath(const QString &path)
{
    return ketupaview::normalizedCollectionPath(fullCollectionPath(path));
}

std::optional<QJsonObject> readStateObject(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaximumStateFileBytes) {
        return std::nullopt;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return std::nullopt;
    }
    return document.object();
}

std::optional<qint64> jsonInteger(const QJsonValue &value)
{
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || number < 0.0 || number > MaximumExactJsonInteger ||
        std::floor(number) != number) {
        return std::nullopt;
    }
    return static_cast<qint64>(number);
}

} // namespace

void CollectionPositionStore::setMaximumAgeDays(int days)
{
    maximumAgeDays_ = std::max(0, days);
}

void CollectionPositionStore::setDirectory(QString directory)
{
    if (directory.isEmpty()) {
        directory_.clear();
        return;
    }
    directory_ = QDir::cleanPath(QDir::fromNativeSeparators(std::move(directory)));
}

QString CollectionPositionStore::stateFilePath(const QString &collectionPath) const
{
    if (directory_.isEmpty()) {
        return {};
    }
    const QByteArray pathBytes = normalizedAbsoluteCollectionPath(collectionPath).toUtf8();
    const QByteArray digest = QCryptographicHash::hash(pathBytes, QCryptographicHash::Sha256)
                                  .toHex();
    return QDir(directory_).filePath(QString::fromLatin1(digest) + QStringLiteral(".json"));
}

std::optional<std::size_t> CollectionPositionStore::read(
    const QString &collectionPath, std::size_t totalPages) const
{
    if (totalPages == 0 || static_cast<double>(totalPages) > MaximumExactJsonInteger) {
        return std::nullopt;
    }
    const QString statePath = stateFilePath(collectionPath);
    if (statePath.isEmpty()) {
        return std::nullopt;
    }
    if (expired(QFileInfo(statePath), QDateTime::currentDateTimeUtc())) {
        return std::nullopt;
    }
    const auto state = readStateObject(statePath);
    if (!state || !state->value(QStringLiteral("collectionPath")).isString() ||
        normalizedAbsoluteCollectionPath(
            state->value(QStringLiteral("collectionPath")).toString()) !=
            normalizedAbsoluteCollectionPath(collectionPath)) {
        return std::nullopt;
    }

    const auto savedTotalPages = jsonInteger(state->value(QStringLiteral("totalPages")));
    const auto savedIndex = jsonInteger(state->value(QStringLiteral("lastPageIndex")));
    if (!savedTotalPages || !savedIndex ||
        *savedTotalPages != static_cast<qint64>(totalPages) ||
        *savedIndex >= *savedTotalPages) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(*savedIndex);
}

bool CollectionPositionStore::write(const QString &collectionPath,
                                    std::size_t lastPageIndex,
                                    std::size_t totalPages) const
{
    if (totalPages == 0 || lastPageIndex >= totalPages ||
        static_cast<double>(totalPages) > MaximumExactJsonInteger) {
        return false;
    }
    const QString statePath = stateFilePath(collectionPath);
    if (statePath.isEmpty()) {
        return false;
    }

    const QString fullPath = fullCollectionPath(collectionPath);
    if (QFileInfo::exists(statePath)) {
        const auto previous = readStateObject(statePath);
        if (previous && previous->value(QStringLiteral("collectionPath")).isString() &&
            normalizedAbsoluteCollectionPath(
                previous->value(QStringLiteral("collectionPath")).toString()) !=
                normalizedAbsoluteCollectionPath(fullPath)) {
            // A digest collision must never replace another collection's state.
            return false;
        }
    }

    if (!QDir().mkpath(directory_)) {
        return false;
    }
    QJsonObject state;
    state.insert(QStringLiteral("collectionPath"), fullPath);
    state.insert(QStringLiteral("lastPageIndex"), static_cast<double>(lastPageIndex));
    state.insert(QStringLiteral("totalPages"), static_cast<double>(totalPages));

    const QByteArray json = QJsonDocument(state).toJson(QJsonDocument::Compact);
    if (json.size() > MaximumStateFileBytes) {
        return false;
    }
    QSaveFile file(statePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    return file.write(json) == json.size() && file.commit();
}

QFileInfoList CollectionPositionStore::storedFiles() const
{
    if (directory_.isEmpty()) {
        return {};
    }
    QFileInfoList files;
    const QFileInfoList candidates =
        QDir(directory_).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Time);
    for (const QFileInfo &candidate : candidates) {
        // Only names write() produces: 64 lower-case hex digits and ".json".
        static const QRegularExpression stateName(QStringLiteral("^[0-9a-f]{64}\\.json$"));
        if (stateName.match(candidate.fileName()).hasMatch()) {
            files.append(candidate);
        }
    }
    return files; // Newest first.
}

bool CollectionPositionStore::expired(const QFileInfo &file, const QDateTime &now) const
{
    if (maximumAgeDays_ <= 0) {
        return false;
    }
    const QDateTime modified = file.lastModified(QTimeZone::UTC);
    return modified.isValid() && modified.addDays(maximumAgeDays_) < now;
}

int CollectionPositionStore::storedCount() const
{
    return static_cast<int>(storedFiles().size());
}

int CollectionPositionStore::prune(const QDateTime &now) const
{
    const QFileInfoList files = storedFiles();
    int removed = 0;
    for (qsizetype index = 0; index < files.size(); ++index) {
        if ((index >= MaximumStoredPositions || expired(files.at(index), now)) &&
            QFile::remove(files.at(index).absoluteFilePath())) {
            ++removed;
        }
    }
    return removed;
}

int CollectionPositionStore::clear() const
{
    int removed = 0;
    for (const QFileInfo &file : storedFiles()) {
        if (QFile::remove(file.absoluteFilePath())) {
            ++removed;
        }
    }
    return removed;
}

} // namespace ketupaview::ui
