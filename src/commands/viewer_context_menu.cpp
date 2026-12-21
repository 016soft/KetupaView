#include "viewer_context_menu.h"

#include "image/image_canvas.h"
#include "platform/file_manager_reveal.h"
#include "theme/application_theme.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QSet>
#include <QUrl>
#include <QWidget>

#include <utility>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {

class PersistentActionMenu final : public QMenu {
public:
    using QMenu::QMenu;

    void keepOpenOnTrigger(QAction *action)
    {
        persistentActions_.insert(action);
    }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QAction *action = actionAt(event->position().toPoint());
        if (event->button() == Qt::LeftButton && persistentActions_.contains(action)) {
            if (action->isEnabled()) {
                action->trigger();
            }
            event->accept();
            return;
        }
        const bool closeParentMenu = event->button() == Qt::LeftButton && action != nullptr &&
                                     action->isEnabled();
        QMenu::mouseReleaseEvent(event);
        if (closeParentMenu) {
            if (auto *parentMenu = qobject_cast<QMenu *>(parentWidget())) {
                parentMenu->close();
            }
        }
    }

private:
    QSet<QAction *> persistentActions_;
};

void removeDarkContextMenuShadow(QMenu *menu, ketupaview::AppearanceMode appearanceMode)
{
#if defined(Q_OS_WIN)
    if (appearanceMode == ketupaview::AppearanceMode::Dark) {
        menu->setWindowFlag(Qt::NoDropShadowWindowHint, true);
        const DWM_WINDOW_CORNER_PREFERENCE squareCorners = DWMWCP_DONOTROUND;
        const HWND menuWindow = reinterpret_cast<HWND>(menu->winId());
        DwmSetWindowAttribute(menuWindow, DWMWA_WINDOW_CORNER_PREFERENCE, &squareCorners,
                              sizeof(squareCorners));
    }
#else
    Q_UNUSED(menu)
    Q_UNUSED(appearanceMode)
#endif
}

} // namespace

namespace ketupaview::ui {

ViewerContextMenu::ViewerContextMenu(QMainWindow *window, Callbacks callbacks, QObject *parent)
    : QObject(parent)
    , window_(window)
    , callbacks_(std::move(callbacks))
{
}

void ViewerContextMenu::setAppearanceMode(ketupaview::AppearanceMode appearanceMode)
{
    appearanceMode_ = appearanceMode;
}

void ViewerContextMenu::show(const QPoint &globalPosition, const ContextMenuState &state,
                             ImageCanvas *imageCanvas)
{
    QMenu menu(window_);
    menu.setObjectName(QStringLiteral("ketupaviewContextMenu"));
    removeDarkContextMenuShadow(&menu, appearanceMode_);
    menu.setStyleSheet(contextMenuStyleSheet(appearanceMode_));
    auto *openFile = menu.addAction(QCoreApplication::translate("MainWindow", "Open file…"));
    openFile->setObjectName(QStringLiteral("contextOpenFileAction"));
    connect(openFile, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::OpenImage,
                                   QStringLiteral("context_menu"));
    });
    auto *openFolder = menu.addAction(QCoreApplication::translate("MainWindow", "Open folder…"));
    openFolder->setObjectName(QStringLiteral("contextOpenFolderAction"));
    connect(openFolder, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::OpenFolder,
                                   QStringLiteral("context_menu"));
    });
    auto *openNewInstance = menu.addAction(
        QCoreApplication::translate("MainWindow", "Open as new instance"));
    openNewInstance->setObjectName(QStringLiteral("contextOpenNewInstanceAction"));
    openNewInstance->setEnabled(state.hasImage && !state.currentPath.isEmpty());
    openNewInstance->setShortcut(callbacks_.openNewInstanceShortcut());
    openNewInstance->setShortcutContext(Qt::WidgetShortcut);
    connect(openNewInstance, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::OpenAsNewInstance,
                                   QStringLiteral("context_menu"));
    });
    auto *closeCurrentSource = menu.addAction(QCoreApplication::translate("MainWindow", "Close"));
    closeCurrentSource->setObjectName(QStringLiteral("contextCloseCurrentSourceAction"));
    closeCurrentSource->setEnabled(state.hasImage || state.hasCurrentImage);
    closeCurrentSource->setShortcut(callbacks_.closeCurrentSourceShortcut());
    closeCurrentSource->setShortcutContext(Qt::WidgetShortcut);
    connect(closeCurrentSource, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::CloseCurrentSource,
                                   QStringLiteral("context_menu"));
    });

    menu.addSeparator();
    auto *firstImage = menu.addAction(QCoreApplication::translate("MainWindow", "First image"));
    firstImage->setObjectName(QStringLiteral("contextFirstImageAction"));
    firstImage->setEnabled(state.hasCurrentImage && state.currentIndex > 0);
    connect(firstImage, &QAction::triggered, this,
            [this] { callbacks_.navigateToBoundary(false); });
    auto *lastImage = menu.addAction(QCoreApplication::translate("MainWindow", "Last image"));
    lastImage->setObjectName(QStringLiteral("contextLastImageAction"));
    lastImage->setEnabled(state.hasCurrentImage && state.currentIndex + 1 < state.imageCount);
    connect(lastImage, &QAction::triggered, this,
            [this] { callbacks_.navigateToBoundary(true); });
    auto *previousCollection = menu.addAction(
        QCoreApplication::translate("MainWindow", "Previous folder/archive"));
    previousCollection->setObjectName(QStringLiteral("contextPreviousCollectionAction"));
    previousCollection->setEnabled(state.collectionCount > 1);
    connect(previousCollection, &QAction::triggered, this,
            [this] { callbacks_.navigateCollection(false); });
    auto *nextCollection = menu.addAction(
        QCoreApplication::translate("MainWindow", "Next folder/archive"));
    nextCollection->setObjectName(QStringLiteral("contextNextCollectionAction"));
    nextCollection->setEnabled(state.collectionCount > 1);
    connect(nextCollection, &QAction::triggered, this,
            [this] { callbacks_.navigateCollection(true); });
    auto *thumbnails =
        menu.addAction(QCoreApplication::translate("MainWindow", "Thumbnails…"));
    thumbnails->setObjectName(QStringLiteral("contextShowThumbnailsAction"));
    thumbnails->setEnabled(state.imageCount > 0);
    connect(thumbnails, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::ShowThumbnails,
                                   QStringLiteral("context_menu"));
    });

    auto *zoomMenu = new PersistentActionMenu(&menu);
    zoomMenu->setObjectName(QStringLiteral("contextZoomMenu"));
    zoomMenu->setTitle(QCoreApplication::translate("MainWindow", "Zoom"));
    menu.addMenu(zoomMenu);
    removeDarkContextMenuShadow(zoomMenu, appearanceMode_);
    zoomMenu->setStyleSheet(contextMenuStyleSheet(appearanceMode_));
    const auto addZoomAction = [this, zoomMenu](const QString &name, const QString &text,
                                                ketupaview::ViewerCommand command,
                                                bool keepOpen) {
        QAction *action = zoomMenu->addAction(text);
        action->setObjectName(name);
        if (keepOpen) {
            zoomMenu->keepOpenOnTrigger(action);
        }
        connect(action, &QAction::triggered, this, [this, command] {
            callbacks_.dispatchCommand(command, QStringLiteral("context_menu"));
        });
        return action;
    };
    addZoomAction(QStringLiteral("contextZoomInAction"),
                  QCoreApplication::translate("MainWindow", "Zoom in"),
                  ketupaview::ViewerCommand::ZoomIn, true);
    addZoomAction(QStringLiteral("contextZoomOutAction"),
                  QCoreApplication::translate("MainWindow", "Zoom out"),
                  ketupaview::ViewerCommand::ZoomOut, true);
    addZoomAction(QStringLiteral("contextResetZoomAction"),
                  QCoreApplication::translate("MainWindow", "Reset zoom"),
                  ketupaview::ViewerCommand::FitToWindow, false);
    zoomMenu->addSeparator();
    addZoomAction(QStringLiteral("contextFitToWindowAction"),
                  QCoreApplication::translate("MainWindow", "Fit to window"),
                  ketupaview::ViewerCommand::FitToWindow, false);
    addZoomAction(QStringLiteral("contextFitToWidthAction"),
                  QCoreApplication::translate("MainWindow", "Fit to width"),
                  ketupaview::ViewerCommand::FitToWidth, false);
    addZoomAction(QStringLiteral("contextActualSizeAction"),
                  QCoreApplication::translate("MainWindow", "Actual size"),
                  ketupaview::ViewerCommand::ActualSize, false);

    QMenu *rotateMenu = menu.addMenu(QCoreApplication::translate("MainWindow", "Rotate"));
    removeDarkContextMenuShadow(rotateMenu, appearanceMode_);
    rotateMenu->setStyleSheet(contextMenuStyleSheet(appearanceMode_));
    const auto addRotateAction = [this, rotateMenu](const QString &text,
                                                    ketupaview::ViewerCommand command) {
        QAction *action = rotateMenu->addAction(text);
        connect(action, &QAction::triggered, this, [this, command] {
            callbacks_.dispatchCommand(command, QStringLiteral("unknown"));
        });
    };
    addRotateAction(QCoreApplication::translate("MainWindow", "Rotate clockwise"),
                    ketupaview::ViewerCommand::RotateClockwise);
    addRotateAction(QCoreApplication::translate("MainWindow", "Rotate counter-clockwise"),
                    ketupaview::ViewerCommand::RotateCounterClockwise);
    rotateMenu->addSeparator();
    addRotateAction(QCoreApplication::translate("MainWindow", "Flip horizontally"),
                    ketupaview::ViewerCommand::FlipHorizontal);
    addRotateAction(QCoreApplication::translate("MainWindow", "Flip vertically"),
                    ketupaview::ViewerCommand::FlipVertical);

    menu.addSeparator();
    auto *containingFolder = menu.addAction(
        QCoreApplication::translate("MainWindow", "Open containing folder"));
    containingFolder->setObjectName(QStringLiteral("contextContainingFolderAction"));
    containingFolder->setEnabled(!state.currentPath.isEmpty());
    connect(containingFolder, &QAction::triggered, this, [state] {
        if (!state.currentPath.isEmpty()) {
            QDesktopServices::openUrl(
                QUrl::fromLocalFile(QFileInfo(state.currentPath).absolutePath()));
        }
    });
    auto *showInFolder = menu.addAction(QCoreApplication::translate("MainWindow", "Show in folder"));
    showInFolder->setObjectName(QStringLiteral("contextShowInFolderAction"));
    showInFolder->setEnabled(!state.currentPath.isEmpty());
    showInFolder->setToolTip(QCoreApplication::translate(
        "MainWindow", "Open the containing folder and select the current file or archive."));
    connect(showInFolder, &QAction::triggered, this, [this, state] {
        ketupaview::platform::showInFolder(state.currentPath, window_);
    });
    menu.addSeparator();
    auto *deleteCurrentFile = menu.addAction(
        QCoreApplication::translate("MainWindow", "Delete current file…"));
    deleteCurrentFile->setObjectName(QStringLiteral("contextDeleteCurrentFileAction"));
    deleteCurrentFile->setEnabled(state.hasImage && !state.currentPath.isEmpty());
    connect(deleteCurrentFile, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::DeleteCurrentFile,
                                   QStringLiteral("context_menu"));
    });
    menu.addSeparator();
    auto *copyImage = menu.addAction(
        QCoreApplication::translate("MainWindow", "Copy image to clipboard"));
    copyImage->setObjectName(QStringLiteral("contextCopyImageAction"));
    copyImage->setEnabled(state.hasImage);
    connect(copyImage, &QAction::triggered, this, [imageCanvas, state] {
        if (state.hasImage && imageCanvas != nullptr) {
            // A page shown reduced is decoded at full resolution first.
            imageCanvas->withFullImage(
                [](const QImage &image) { QApplication::clipboard()->setImage(image); });
        }
    });
    menu.addSeparator();
    auto *exitAction = menu.addAction(QCoreApplication::translate("MainWindow", "Exit"));
    exitAction->setObjectName(QStringLiteral("contextExitAction"));
    connect(exitAction, &QAction::triggered, window_, &QWidget::close);
    menu.exec(globalPosition);
}

} // namespace ketupaview::ui
