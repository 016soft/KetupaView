#pragma once

#include <ketupaview/core/viewer_command.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QObject>
#include <QMap>
#include <QPoint>
#include <QString>

#include <cstddef>
#include <functional>

class QMainWindow;
class QMenuBar;
class QWidget;
class QAction;
class QActionGroup;
class ImageCanvas;

class ViewerActions final : public QObject {
public:
    struct Callbacks {
        std::function<void(ketupaview::ViewerCommand, const QString &)> dispatchCommand;
        std::function<void(bool)> alwaysShowMenuBarChanged;
        std::function<void(bool)> showExifInformationChanged;
        std::function<void(bool)> navigateToBoundary;
        std::function<void(bool)> navigateCollection;
        std::function<void(int)> slideshowIntervalSelected;
        std::function<void(bool)> slideshowRepeatChanged;
        std::function<void(bool)> slideshowRandomChanged;
    };

    struct ContextMenuState {
        bool hasCurrentImage = false;
        std::size_t currentIndex = 0;
        std::size_t imageCount = 0;
        std::size_t collectionCount = 0;
        QString currentPath;
        bool hasImage = false;
    };

    ViewerActions(QMainWindow *window, QMenuBar *menuBar, Callbacks callbacks);

    void create(const ketupaview::ViewerPreferences &preferences);
    void retranslate();
    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
    void setSlideshowInterval(int intervalSeconds);
    void showContextMenu(const QPoint &globalPosition, const ContextMenuState &state,
                         ImageCanvas *imageCanvas);

private:
    void createFileMenu(const ketupaview::ViewerPreferences &preferences);
    void createNavigationMenu();
    void createSlideshowMenu(const ketupaview::ViewerPreferences &preferences);
    void createViewMenu(const ketupaview::ViewerPreferences &preferences);
    void registerWindowShortcut(QAction *action);
    void bindCommand(QAction *action, ketupaview::ViewerCommand command);

    QMainWindow *window_ = nullptr;
    QMenuBar *menuBar_ = nullptr;
    Callbacks callbacks_;
    QAction *alwaysShowMenuBarAction_ = nullptr;
    QAction *showExifInformationAction_ = nullptr;
    QAction *openNewInstanceAction_ = nullptr;
    QAction *closeCurrentSourceAction_ = nullptr;
    QAction *slideshowStopAction_ = nullptr;
    QAction *slideshowRepeatAction_ = nullptr;
    QAction *slideshowRandomAction_ = nullptr;
    QActionGroup *slideshowIntervalGroup_ = nullptr;
    QMap<int, QAction *> slideshowIntervalActions_;
    ketupaview::AppearanceMode appearanceMode_ = ketupaview::AppearanceMode::Dark;
};
