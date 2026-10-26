#pragma once

#include <ketupaview/core/viewer_command.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QKeySequence>
#include <QObject>
#include <QPoint>
#include <QString>

#include <cstddef>
#include <functional>

class ImageCanvas;
class QMainWindow;

namespace ketupaview::ui {

class ViewerContextMenu final : public QObject {
public:
    struct ContextMenuState {
        bool hasCurrentImage = false;
        std::size_t currentIndex = 0;
        std::size_t imageCount = 0;
        std::size_t collectionCount = 0;
        QString currentPath;
        bool hasImage = false;
    };

    struct Callbacks {
        std::function<void(ketupaview::ViewerCommand, const QString &)> dispatchCommand;
        std::function<void(bool)> navigateToBoundary;
        std::function<void(bool)> navigateCollection;
        std::function<QKeySequence()> openNewInstanceShortcut;
        std::function<QKeySequence()> closeCurrentSourceShortcut;
    };

    ViewerContextMenu(QMainWindow *window, Callbacks callbacks, QObject *parent = nullptr);

    void setAppearanceMode(ketupaview::AppearanceMode appearanceMode);
    void show(const QPoint &globalPosition, const ContextMenuState &state,
              ImageCanvas *imageCanvas);

private:
    QMainWindow *window_ = nullptr;
    Callbacks callbacks_;
    ketupaview::AppearanceMode appearanceMode_ = ketupaview::AppearanceMode::Dark;
};

} // namespace ketupaview::ui
