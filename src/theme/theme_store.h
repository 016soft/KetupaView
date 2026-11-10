#pragma once

#include "viewer_theme.h"

#include <QObject>
#include <QString>

class QFileSystemWatcher;

// Owns the loaded themes: the built-ins plus theme.ini.
// The file (and its folder, so a newly created or replaced file is noticed)
// is watched; `changed` is emitted when a reload gives different themes.
class ThemeStore final : public QObject {
    Q_OBJECT

public:
    explicit ThemeStore(QString filePath, QObject *parent = nullptr);

    [[nodiscard]] QString filePath() const;
    [[nodiscard]] const ketupaview::ui::themes::ThemeCatalog &catalog() const;
    // Re-reads the file; returns true when the themes changed.
    bool reload();

signals:
    void changed();

private:
    void watch();

    QString filePath_;
    QFileSystemWatcher *watcher_ = nullptr;
    ketupaview::ui::themes::ThemeCatalog catalog_;
};
