#include "viewer_settings_store.h"

#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>

#include <utility>

namespace ketupaview::ui {
namespace {

const QString GeometryKey = QStringLiteral("window/geometry");
const QString PositionStoreKeyKey = QStringLiteral("files/positionKey");
constexpr int PositionStoreKeyBytes = 32;

QByteArray randomKey()
{
    QByteArray key(PositionStoreKeyBytes, Qt::Uninitialized);
    QRandomGenerator::system()->generate(
        reinterpret_cast<quint32 *>(key.data()),
        reinterpret_cast<quint32 *>(key.data() + key.size()));
    return key;
}
const QString LastDirectoryKey = QStringLiteral("files/lastDirectory");
// Replaced by per-collection position files; removed on startup.
const QString LegacyRememberedPagesKey = QStringLiteral("files/rememberedPages");
const QString FolderPageBoundaryKey = ketupaview::generalSettingsKey(u"folderPageBoundary");
// Replaced by FolderPageBoundaryKey; ViewerPreferences::load() still reads it.
const QString LegacyPageBoundaryKey = ketupaview::generalSettingsKey(u"pageBoundary");

} // namespace

ViewerSettingsStore::ViewerSettingsStore(QString filePath)
    : filePath_(std::move(filePath))
{
}

std::unique_ptr<QSettings> ViewerSettingsStore::open() const
{
    if (!filePath_.isEmpty()) {
        return std::make_unique<QSettings>(filePath_, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope,
                                       QStringLiteral("KetupaView"), QStringLiteral("KetupaView"));
}

QString ViewerSettingsStore::filePath() const
{
    return open()->fileName();
}

ViewerSettingsStore::StartupState ViewerSettingsStore::loadStartupState()
{
    const auto settings = open();
    StartupState state;
    state.geometry = settings->value(GeometryKey).toByteArray();
    state.positionStoreDirectory = QDir(QFileInfo(settings->fileName()).absolutePath())
                                       .filePath(QStringLiteral("collection-positions"));
    state.positionStoreKey =
        QByteArray::fromHex(settings->value(PositionStoreKeyKey).toString().toLatin1());
    if (state.positionStoreKey.size() != PositionStoreKeyBytes) {
        state.positionStoreKey = randomKey();
        settings->setValue(PositionStoreKeyKey,
                           QString::fromLatin1(state.positionStoreKey.toHex()));
        settings->sync();
    }
    if (settings->contains(LegacyRememberedPagesKey)) {
        settings->remove(LegacyRememberedPagesKey);
        settings->sync();
    }
    state.preferences = ViewerPreferences::load(*settings);
    savedPreferenceValues_ = state.preferences.settingsValues();
    state.lastDirectory = state.preferences.rememberLastDirectory
                              ? settings->value(LastDirectoryKey, QDir::homePath()).toString()
                              : QDir::homePath();
    if (!QDir(state.lastDirectory).exists()) {
        state.lastDirectory = QDir::homePath();
    }
    return state;
}

void ViewerSettingsStore::savePreferences(const ViewerPreferences &preferences)
{
    const auto settings = open();
    QVariantMap values = preferences.settingsValues();
    if (!savedPreferenceValues_) {
        preferences.save(*settings);
    } else {
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            if (savedPreferenceValues_->value(it.key()) != it.value()) {
                settings->setValue(it.key(), it.value());
            }
        }
        if (savedPreferenceValues_->value(FolderPageBoundaryKey) !=
            values.value(FolderPageBoundaryKey)) {
            // load() falls back to the legacy key while the new one is absent.
            settings->remove(LegacyPageBoundaryKey);
        }
    }
    settings->sync();
    savedPreferenceValues_ = std::move(values);
}

void ViewerSettingsStore::saveOnClose(const QByteArray &geometry, const QString &lastDirectory,
                                      bool rememberLastDirectory) const
{
    const auto settings = open();
    settings->setValue(GeometryKey, geometry);
    if (rememberLastDirectory) {
        settings->setValue(LastDirectoryKey, lastDirectory);
    } else {
        settings->remove(LastDirectoryKey);
    }
    settings->sync();
}

} // namespace ketupaview::ui
