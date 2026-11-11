#include "main_window_smoke_tests.h"
#include "window/source_session.h"
#include "image/image_canvas.h"
#include <ketupaview/archive/archive_format.h>
#include "image/image_loading_controller.h"
#include "navigation/image_navigation_controller.h"
#include "window/title_bar_button.h"
#include "window/window_chrome.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QStatusBar>
#include <QToolButton>
#include <QUrl>

bool MainWindowSmokeTests::smokeTest() const
{
    const QLayout *titleLayout = windowChrome_->titleBar() == nullptr ? nullptr : windowChrome_->titleBar()->layout();
    const QImage iconSource(QStringLiteral(":/icons/ketupaview.png"));
    const QLabel *titleIcon = windowChrome_->titleBar() == nullptr
                                  ? nullptr
                                  : windowChrome_->titleBar()->findChild<QLabel *>(
                                      QStringLiteral("ketupaviewWindowIcon"));
    const QMenu *helpMenu = windowChrome_->menuBar() == nullptr
                                ? nullptr
                                : windowChrome_->menuBar()->findChild<QMenu *>(
                                      QStringLiteral("helpMenu"));
    const QAction *checkForUpdatesAction =
        findChild<QAction *>(QStringLiteral("checkForUpdatesAction"));
    const QAction *aboutAction = findChild<QAction *>(QStringLiteral("aboutAction"));
    const auto hasVisibleGlyph = [](QToolButton *button) {
        if (button == nullptr) {
            return false;
        }
        const QImage image = button->grab().toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixelColor(x, y).alpha() != 0) {
                    return true;
                }
            }
        }
        return false;
    };
    return windowTitle() == QStringLiteral("KetupaView") && canvas_ != nullptr &&
           iconSource.size() == QSize(2048, 2048) && titleIcon != nullptr &&
           !titleIcon->pixmap(Qt::ReturnByValue).isNull() &&
           centralWidget() == windowChrome_->centralContainer() && canvas_->parentWidget() == windowChrome_->centralContainer() &&
           windowChrome_->menuBar() != nullptr && windowChrome_->titleBar() != nullptr && !canvas_->hasImage() &&
           !windowIcon().isNull() && windowChrome_->minimizeButton() != nullptr && windowChrome_->maximizeButton() != nullptr &&
           windowChrome_->fullscreenButton() != nullptr && windowChrome_->closeButton() != nullptr &&
            titleLayout != nullptr && titleLayout->indexOf(windowChrome_->fullscreenButton()) <
                                         titleLayout->indexOf(windowChrome_->maximizeButton()) &&
            titleLayout->indexOf(windowChrome_->maximizeButton()) <
                titleLayout->indexOf(windowChrome_->minimizeButton()) &&
            titleLayout->indexOf(windowChrome_->minimizeButton()) <
                titleLayout->indexOf(windowChrome_->closeButton()) &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->fullscreenButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Fullscreen &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->maximizeButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Maximize &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->minimizeButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Minimize &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->closeButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Close &&
            hasVisibleGlyph(windowChrome_->fullscreenButton()) &&
            hasVisibleGlyph(windowChrome_->maximizeButton()) &&
            hasVisibleGlyph(windowChrome_->minimizeButton()) &&
            hasVisibleGlyph(windowChrome_->closeButton()) &&
            windowChrome_->titleBar()->styleSheet().contains(QStringLiteral("border-radius: 0px")) &&
            findChild<QAction *>(QStringLiteral("exitAction")) != nullptr &&
            helpMenu != nullptr && helpMenu->actions().size() == 2 &&
            checkForUpdatesAction != nullptr && !checkForUpdatesAction->isEnabled() &&
            aboutAction != nullptr;
}

bool MainWindowSmokeTests::dragDropSmokeTest(const QString &path, const QString &expectedEntryPath)
{
    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    const auto dropOn = [this, &absolutePath, &expectedEntryPath](QWidget *target) {
        QMimeData mimeData;
        mimeData.setUrls({QUrl(QStringLiteral("https://example.invalid/ignored.png")),
                          QUrl::fromLocalFile(absolutePath)});

        QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, &mimeData, Qt::LeftButton,
                              Qt::NoModifier);
        QCoreApplication::sendEvent(target, &enter);
        if (!enter.isAccepted()) {
            return false;
        }
        QDragMoveEvent move(QPoint(20, 20), Qt::CopyAction, &mimeData, Qt::LeftButton,
                            Qt::NoModifier);
        QCoreApplication::sendEvent(target, &move);
        if (!move.isAccepted()) {
            return false;
        }
        QDropEvent drop(QPointF(20, 20), Qt::CopyAction, &mimeData, Qt::LeftButton,
                        Qt::NoModifier);
        QCoreApplication::sendEvent(target, &drop);
        return drop.isAccepted() && waitForPendingLoads(5000) && canvas_->hasImage() &&
               sourceSession_->currentPath() == absolutePath && sourceSession_->currentEntryPath() == expectedEntryPath;
    };

    return dropOn(canvas_) && dropOn(this);
}
