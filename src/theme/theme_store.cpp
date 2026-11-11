#include "theme_store.h"

#include "theme_file.h"

#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>

using ketupaview::ui::themes::loadThemes;
using ketupaview::ui::themes::ThemeCatalog;

ThemeStore::ThemeStore(QString filePath, QObject *parent)
    : QObject(parent)
    , filePath_(std::move(filePath))
    , watcher_(new QFileSystemWatcher(this))
    , catalog_(loadThemes(filePath_))
{
    const auto reloadAndNotify = [this] {
        // Editors often save by replacing the file, which drops the watch.
        watch();
        if (reload()) {
            emit changed();
        }
    };
    connect(watcher_, &QFileSystemWatcher::fileChanged, this, reloadAndNotify);
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, reloadAndNotify);
    watch();
}

QString ThemeStore::filePath() const
{
    return filePath_;
}

const ThemeCatalog &ThemeStore::catalog() const
{
    return catalog_;
}

bool ThemeStore::reload()
{
    ThemeCatalog loaded = loadThemes(filePath_);
    if (loaded.themes == catalog_.themes && loaded.warnings == catalog_.warnings) {
        return false;
    }
    catalog_ = std::move(loaded);
    return true;
}

void ThemeStore::watch()
{
    if (filePath_.isEmpty()) {
        return;
    }
    const QFileInfo file(filePath_);
    if (file.exists() && !watcher_->files().contains(file.absoluteFilePath())) {
        watcher_->addPath(file.absoluteFilePath());
    }
    if (file.absoluteDir().exists() && !watcher_->directories().contains(file.absolutePath())) {
        watcher_->addPath(file.absolutePath());
    }
}
