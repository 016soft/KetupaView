#include "main_window_smoke_tests.h"

#include "navigation/image_navigation_controller.h"
#include "thumbnails/thumbnail_list_model.h"
#include "thumbnails/thumbnail_overview_window.h"
#include "navigation/source_session.h"

#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QListView>
#include <QMouseEvent>
#include <QThread>

namespace {

template <typename Done>
bool waitUntil(Done done, int timeoutMilliseconds)
{
    QDeadlineTimer deadline(timeoutMilliseconds);
    while (!done() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    }
    return done();
}

} // namespace

bool MainWindowSmokeTests::thumbnailOverviewSmokeTest(const QString &archivePath,
                                                      const QString &screenshotPath)
{
    const auto fail = [](int step) {
        qWarning().noquote() << "thumbnail overview smoke test failed at step" << step;
        return false;
    };
    dispatchCommand(ketupaview::ViewerCommand::ShowThumbnails, std::nullopt,
                    QStringLiteral("smoke_test"));
    const auto *early = findChild<ketupaview::ui::ThumbnailOverviewWindow *>(
        QStringLiteral("thumbnailOverview"));
    if (early != nullptr && early->isVisible()) {
        return fail(7);
    }
    openImage(archivePath);
    if (!waitForPendingLoads(10000) || navigationController_->sequence().count() < 3) {
        return fail(1);
    }
    dispatchCommand(ketupaview::ViewerCommand::ShowThumbnails, std::nullopt,
                    QStringLiteral("smoke_test"));
    auto *overview = findChild<ketupaview::ui::ThumbnailOverviewWindow *>(
        QStringLiteral("thumbnailOverview"));
    if (overview == nullptr || !overview->isVisible()) {
        return fail(2);
    }
    QListView *view = overview->view();
    const auto *model = static_cast<const ketupaview::ui::ThumbnailListModel *>(view->model());
    if (model->rowCount() != static_cast<int>(navigationController_->sequence().count()) ||
        view->currentIndex().row() != 0) {
        return fail(3);
    }
    const auto ready = [model](int row) {
        return model->data(model->index(row), ketupaview::ui::ThumbnailListModel::StateRole)
                   .toInt() == static_cast<int>(ketupaview::ui::ThumbnailListModel::State::Ready);
    };
    // Every page is on screen, so the archive pass makes all of them. Closing
    // the window earlier would cancel the pass (on a slow machine before the
    // last thumbnails are written), so wait for all.
    const auto allReady = [model, &ready] {
        for (int row = 0; row < model->rowCount(); ++row) {
            if (!ready(row)) {
                return false;
            }
        }
        return true;
    };
    if (!waitUntil(allReady, 60000)) {
        return fail(4);
    }
    if (!screenshotPath.isEmpty()) {
        (void)overview->grab().save(screenshotPath);
    }
    const QPoint third = view->visualRect(model->index(2)).center();
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(third),
                      QPointF(view->viewport()->mapToGlobal(third)), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(third),
                        QPointF(view->viewport()->mapToGlobal(third)), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &press);
    QApplication::sendEvent(view->viewport(), &release);
    if (!waitForPendingLoads(10000) || navigationController_->sequence().currentIndex() != 2) {
        return fail(5);
    }
    // The overview follows the main window's page.
    if (!waitUntil([view] { return view->currentIndex().row() == 2; }, 2000)) {
        return fail(6);
    }
    // The main window's Thumbnails shortcut closes the overview.
    bool closesWithShortcut = false;
    for (QAction *action : overview->actions()) {
        if (action->shortcuts().contains(QKeySequence(Qt::Key_T))) {
            action->trigger();
            closesWithShortcut = !overview->isVisible();
        }
    }
    if (!closesWithShortcut) {
        return fail(8);
    }
    return true;
}
