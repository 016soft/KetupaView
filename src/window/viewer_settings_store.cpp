#include "viewer_settings_store.h"

#include <QDir>
#include <QFileInfo>

#include <utility>

namespace ketupaview::ui {
namespace {

const QString GeometryKey = QStringLiteral("window/geometry");
const QString LastDirectoryKey = QStringLiteral("files/lastDirectory");
// Replaced by per-collection position files; removed on startup.
const QString LegacyRememberedPagesKey = QStringLiteral("files/rememberedPages");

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

ViewerSettingsStore::StartupState ViewerSettingsStore::loadStartupState() const
{
    const auto settings = open();
    StartupState state;
    state.geometry = settings->value(GeometryKey).toByteArray();
    state.positionStoreDirectory = QDir(QFileInfo(settings->fileName()).absolutePath())
                                       .filePath(QStringLiteral("collection-positions"));
    if (settings->contains(LegacyRememberedPagesKey)) {
        settings->remove(LegacyRememberedPagesKey);
        settings->sync();
    }
    state.preferences = ViewerPreferences::load(*settings);
    state.lastDirectory = state.preferences.rememberLastDirectory
                              ? settings->value(LastDirectoryKey, QDir::homePath()).toString()
                              : QDir::homePath();
    if (!QDir(state.lastDirectory).exists()) {
        state.lastDirectory = QDir::homePath();
    }
    return state;
}

void ViewerSettingsStore::savePreferences(const ViewerPreferences &preferences) const
{
    const auto settings = open();
    preferences.save(*settings);
    settings->sync();
}

void ViewerSettingsStore::saveOnClose(const QByteArray &geometry, const QString &lastDirectory,
                                      const ViewerPreferences &preferences) const
{
    const auto settings = open();
    settings->setValue(GeometryKey, geometry);
    if (preferences.rememberLastDirectory) {
        settings->setValue(LastDirectoryKey, lastDirectory);
    } else {
        settings->remove(LastDirectoryKey);
    }
    preferences.save(*settings);
    settings->sync();
}

} // namespace ketupaview::ui
