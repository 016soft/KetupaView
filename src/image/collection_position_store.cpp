#include "collection_position_store.h"

#include <ketupaview/core/collection_path.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ketupaview::ui {
namespace {

constexpr double MaximumExactJsonInteger = 9007199254740991.0;
// Current files are tiny. Files of the older format held the full collection
// path, so reading them allows long non-ASCII paths.
constexpr qint64 MaximumStateFileBytes = 64 * 1024;
constexpr int StateFormatVersion = 2;
const QString CheckKey = QStringLiteral("check");
const QString VersionKey = QStringLiteral("version");
// Only in files of the older format.
const QString LegacyPathKey = QStringLiteral("collectionPath");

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

std::optional<qint64> jsonInteger(const QJsonValue &value);

struct Position final {
    std::size_t lastPageIndex = 0;
    std::size_t totalPages = 0;
};

// The saved page and page count, when both are valid.
std::optional<Position> savedPosition(const QJsonObject &state)
{
    const auto totalPages = jsonInteger(state.value(QStringLiteral("totalPages")));
    const auto index = jsonInteger(state.value(QStringLiteral("lastPageIndex")));
    if (!totalPages || !index || *totalPages == 0 || *index >= *totalPages) {
        return std::nullopt;
    }
    return Position{static_cast<std::size_t>(*index), static_cast<std::size_t>(*totalPages)};
}

bool writeState(const QString &directory, const QString &statePath, const QJsonObject &state)
{
    if (!QDir().mkpath(directory)) {
        return false;
    }
    const QByteArray json = QJsonDocument(state).toJson(QJsonDocument::Compact);
    QSaveFile file(statePath);
    return file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit();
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

void CollectionPositionStore::setMaximumEntries(int entries)
{
    maximumEntries_ = entries < 0 ? -1 : entries;
}

void CollectionPositionStore::setKey(QByteArray key)
{
    key_ = std::move(key);
}

void CollectionPositionStore::setDirectory(QString directory)
{
    if (directory.isEmpty()) {
        directory_.clear();
        return;
    }
    directory_ = QDir::cleanPath(QDir::fromNativeSeparators(std::move(directory)));
}

QByteArray CollectionPositionStore::digest(const char *purpose,
                                          const QString &collectionPath) const
{
    // Distinct purposes give independent digests from one key.
    QByteArray message(purpose);
    message.append('\0');
    message.append(normalizedAbsoluteCollectionPath(collectionPath).toUtf8());
    return QMessageAuthenticationCode::hash(message, key_, QCryptographicHash::Sha256).toHex();
}

QString CollectionPositionStore::stateFilePath(const QString &collectionPath) const
{
    if (directory_.isEmpty()) {
        return {};
    }
    return QDir(directory_).filePath(QString::fromLatin1(digest("name", collectionPath)) +
                                     QStringLiteral(".json"));
}

QString CollectionPositionStore::legacyStateFilePath(const QString &collectionPath) const
{
    if (directory_.isEmpty()) {
        return {};
    }
    const QByteArray pathBytes = normalizedAbsoluteCollectionPath(collectionPath).toUtf8();
    const QByteArray name = QCryptographicHash::hash(pathBytes, QCryptographicHash::Sha256)
                                .toHex();
    return QDir(directory_).filePath(QString::fromLatin1(name) + QStringLiteral(".json"));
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
    std::optional<Position> saved;
    if (const auto state = readStateObject(statePath)) {
        if (state->value(CheckKey).toString().toLatin1() == digest("check", collectionPath)) {
            saved = savedPosition(*state);
        }
    } else if (const auto legacy = readStateObject(legacyStateFilePath(collectionPath))) {
        // Not migrated yet (migrateLegacy runs in the background).
        if (legacy->value(LegacyPathKey).isString() &&
            normalizedAbsoluteCollectionPath(legacy->value(LegacyPathKey).toString()) ==
                normalizedAbsoluteCollectionPath(collectionPath)) {
            saved = savedPosition(*legacy);
        }
    }
    if (!saved || saved->totalPages != totalPages) {
        return std::nullopt;
    }
    return saved->lastPageIndex;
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
    const QByteArray check = digest("check", collectionPath);
    if (const auto previous = readStateObject(statePath)) {
        if (previous->value(CheckKey).toString().toLatin1() != check) {
            // A name collision must never replace another collection's state.
            return false;
        }
    }
    QJsonObject state;
    state.insert(VersionKey, StateFormatVersion);
    state.insert(CheckKey, QString::fromLatin1(check));
    state.insert(QStringLiteral("lastPageIndex"), static_cast<double>(lastPageIndex));
    state.insert(QStringLiteral("totalPages"), static_cast<double>(totalPages));
    if (!writeState(directory_, statePath, state)) {
        return false;
    }
    // An older-format file for this collection is outdated now.
    const QString legacyPath = legacyStateFilePath(collectionPath);
    if (const auto legacy = readStateObject(legacyPath)) {
        if (legacy->value(LegacyPathKey).isString() &&
            normalizedAbsoluteCollectionPath(legacy->value(LegacyPathKey).toString()) ==
                normalizedAbsoluteCollectionPath(collectionPath)) {
            QFile::remove(legacyPath);
        }
    }
    return true;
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

int CollectionPositionStore::storedCount() const
{
    return static_cast<int>(storedFiles().size());
}

int CollectionPositionStore::prune() const
{
    if (maximumEntries_ < 0) {
        return 0;
    }
    const QFileInfoList files = storedFiles();
    int removed = 0;
    for (qsizetype index = maximumEntries_; index < files.size(); ++index) {
        if (QFile::remove(files.at(index).absoluteFilePath())) {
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

int CollectionPositionStore::migrateLegacy() const
{
    int migrated = 0;
    for (const QFileInfo &file : storedFiles()) {
        const auto legacy = readStateObject(file.absoluteFilePath());
        if (!legacy || !legacy->value(LegacyPathKey).isString()) {
            continue; // Current format, or unreadable.
        }
        const QString collectionPath = legacy->value(LegacyPathKey).toString();
        const auto saved = savedPosition(*legacy);
        const QString statePath = stateFilePath(collectionPath);
        const QDateTime modified = file.lastModified();
        if (saved && !QFileInfo::exists(statePath)) {
            QJsonObject state;
            state.insert(VersionKey, StateFormatVersion);
            state.insert(CheckKey, QString::fromLatin1(digest("check", collectionPath)));
            state.insert(QStringLiteral("lastPageIndex"),
                         static_cast<double>(saved->lastPageIndex));
            state.insert(QStringLiteral("totalPages"), static_cast<double>(saved->totalPages));
            if (!writeState(directory_, statePath, state)) {
                continue; // Keep the old file; try again next time.
            }
            // Keep its place in the "most recently written" order.
            QFile written(statePath);
            if (written.open(QIODevice::ReadWrite)) {
                written.setFileTime(modified, QFileDevice::FileModificationTime);
            }
        }
        if (QFile::remove(file.absoluteFilePath())) {
            ++migrated;
        }
    }
    return migrated;
}

} // namespace ketupaview::ui
