// ViewerCommandDispatcher and NavigationCommands: command routing, trace
// bookkeeping, view commands, the Escape behaviour, and the page boundary
// policy with its first/last image toast.
#include "image/image_canvas.h"
#include "image/image_loading_controller.h"
#include "navigation/image_navigation_controller.h"
#include "navigation/navigation_commands.h"
#include "performance/navigation_trace_session.h"
#include "commands/viewer_command_dispatcher.h"

#include <QApplication>
#include <QImage>
#include <QStringList>
#include <QWidget>

#include <cmath>
#include <iostream>
#include <memory>
#include <mutex>
#include <vector>

namespace {

using ketupaview::ImageReference;
using ketupaview::NavigationBoundary;
using ketupaview::ViewerCommand;
using ketupaview::ui::NavigationCommands;
using ketupaview::ui::NavigationTraceRecord;
using ketupaview::ui::ViewerCommandDispatcher;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

class MemorySink final : public ketupaview::ui::NavigationTraceSink {
public:
    void accept(NavigationTraceRecord record, bool) noexcept override
    {
        std::lock_guard lock(mutex_);
        records_.push_back(std::move(record));
    }
    void close(qint64) noexcept override {}

    // The outcome of the operation_end record of `kind`, or empty.
    [[nodiscard]] QStringList outcomes(const QString &kind)
    {
        std::lock_guard lock(mutex_);
        QStringList result;
        for (const NavigationTraceRecord &record : records_) {
            if (record.type == NavigationTraceRecord::Type::OperationEnd && record.kind == kind) {
                result.append(record.outcome);
            }
        }
        return result;
    }

private:
    std::mutex mutex_;
    std::vector<NavigationTraceRecord> records_;
};

ImageReference page(int index)
{
    return ImageReference{"/pictures/p" + std::to_string(index) + ".png", {}};
}

// A navigation controller on three pages, a canvas and the two command
// components, recording what they ask of the window.
struct Fixture final {
    ketupaview::ViewerPreferences preferences;
    QWidget window;
    ImageCanvas *canvas = nullptr;
    ketupaview::ui::ImageLoadingController loader;
    std::unique_ptr<ketupaview::ui::ImageNavigationController> navigation;
    std::unique_ptr<NavigationCommands> navigationCommands;
    std::unique_ptr<ViewerCommandDispatcher> dispatcher;

    std::vector<ImageReference> requests;
    QStringList toasts;
    bool archive = false;
    int slideshowStops = 0;
    std::vector<quint64> collectionOperations;
    QString dialogAnswer;
    QStringList opened;
    std::vector<quint64> openOperations;
    std::vector<quint64> deleteOperations;
    int viewChanges = 0;
    int windowStateChanges = 0;

    Fixture()
    {
        window.resize(400, 300);
        canvas = new ImageCanvas(&window);
        canvas->setGeometry(window.rect());
        navigation = std::make_unique<ketupaview::ui::ImageNavigationController>(
            &loader,
            [this](const ImageReference &source, bool, quint64) { requests.push_back(source); },
            [](const QString &, int) {});
        NavigationCommands::Callbacks callbacks;
        callbacks.showingArchive = [this] { return archive; };
        callbacks.showToast = [this](const QString &message) { toasts.append(message); };
        callbacks.stopSlideshow = [this] { ++slideshowStops; };
        callbacks.collectionOpening = [this](quint64 id) { collectionOperations.push_back(id); };
        navigationCommands = std::make_unique<NavigationCommands>(*navigation, preferences,
                                                                  std::move(callbacks));
        ViewerCommandDispatcher::Actions actions;
        actions.askForSource = [this](ViewerCommand) { return dialogAnswer; };
        actions.openSource = [this](const QString &path, quint64 id, const QString &) {
            opened.append(path);
            openOperations.push_back(id);
        };
        actions.deleteCurrentFile = [this](quint64 id) { deleteOperations.push_back(id); };
        actions.viewChanged = [this] { ++viewChanges; };
        actions.windowStateChanged = [this] { ++windowStateChanges; };
        dispatcher = std::make_unique<ViewerCommandDispatcher>(
            window, *canvas, *navigationCommands, preferences, std::move(actions));
        QImage image(80, 40, QImage::Format_ARGB32);
        image.fill(Qt::blue);
        canvas->setImage(image);
        window.show();
        QCoreApplication::processEvents();
    }

    void showPage(int index)
    {
        navigation->sequence().setPages({page(0), page(1), page(2)}, page(index));
        requests.clear();
        toasts.clear();
    }
};

bool viewCommandsChangeTheCanvas()
{
    Fixture fixture;
    bool ok = true;
    const double fitted = fixture.canvas->zoomScale();
    fixture.dispatcher->dispatch(ViewerCommand::ZoomIn, QPointF(10, 10), QStringLiteral("mouse"));
    ok &= check(std::abs(fixture.canvas->zoomScale() - fitted * ViewerCommandDispatcher::ZoomStep) <
                    1e-9,
                "ZoomIn at the pointer zooms by one step");
    fixture.dispatcher->dispatch(ViewerCommand::ZoomOut);
    ok &= check(std::abs(fixture.canvas->zoomScale() - fitted) < 1e-9,
                "ZoomOut from the center zooms back by one step");
    ok &= check(fixture.viewChanges == 2, "zoom commands report the changed view");
    fixture.dispatcher->dispatch(ViewerCommand::RotateClockwise);
    ok &= check(fixture.canvas->displaySize() == QSize(40, 80),
                "RotateClockwise turns the image a quarter");
    ok &= check(fixture.viewChanges == 3, "a rotation reports the changed view");
    fixture.dispatcher->dispatch(ViewerCommand::FlipHorizontal);
    fixture.dispatcher->dispatch(ViewerCommand::FlipVertical);
    ok &= check(fixture.viewChanges == 3, "flips leave the status as it is");
    return ok;
}

bool openDialogsTraceAfterTheDialog()
{
    auto sink = std::make_shared<MemorySink>();
    ketupaview::ui::NavigationTraceSession session(sink, QStringLiteral("dispatcher"),
                                                    QStringLiteral("test"));
    Fixture fixture;
    bool ok = true;
    fixture.dispatcher->dispatch(ViewerCommand::OpenImage, std::nullopt,
                                 QStringLiteral("keyboard"));
    ok &= check(fixture.opened.isEmpty(), "a cancelled open dialog opens nothing");
    fixture.dialogAnswer = QStringLiteral("/pictures");
    fixture.dispatcher->dispatch(ViewerCommand::OpenFolder, std::nullopt,
                                 QStringLiteral("keyboard"));
    ok &= check(fixture.opened == QStringList{QStringLiteral("/pictures")},
                "a chosen folder is opened");
    ok &= check(fixture.openOperations.size() == 1 && fixture.openOperations.front() != 0,
                "the open gets a trace operation begun after the dialog");
    fixture.dispatcher->dispatch(ViewerCommand::DeleteCurrentFile);
    ok &= check(fixture.deleteOperations.size() == 1 && fixture.deleteOperations.front() != 0,
                "deletion receives its trace operation");
    fixture.dispatcher->dispatch(ViewerCommand::FitToWindow);
    QCoreApplication::processEvents();
    ok &= check(sink->outcomes(QStringLiteral("open_image")) ==
                    QStringList{ketupaview::ui::traceOutcomeName(
                        ketupaview::ui::TraceOutcome::Cancelled)},
                "a cancelled open dialog ends its operation as cancelled");
    ok &= check(sink->outcomes(QStringLiteral("open_folder")).isEmpty(),
                "the open completes its own operation, not the dispatcher");
    ok &= check(sink->outcomes(QStringLiteral("delete_current_file")).isEmpty(),
                "deletion completes its own operation");
    return ok;
}

bool escapeFollowsThePreference()
{
    bool ok = true;
    {
        Fixture fixture;
        fixture.preferences.escapeBehavior = ketupaview::EscapeBehavior::DoNothing;
        fixture.dispatcher->dispatch(ViewerCommand::ExitFullscreen);
        ok &= check(fixture.window.isVisible(), "Escape set to nothing keeps the window open");
        fixture.preferences.escapeBehavior = ketupaview::EscapeBehavior::ExitFullscreen;
        fixture.dispatcher->dispatch(ViewerCommand::ExitFullscreen);
        ok &= check(fixture.window.isVisible() && fixture.windowStateChanges == 0,
                    "Escape outside fullscreen changes nothing");
        fixture.dispatcher->dispatch(ViewerCommand::ToggleFullscreen);
        ok &= check(fixture.windowStateChanges == 1, "toggling fullscreen updates the chrome");
        fixture.preferences.escapeBehavior = ketupaview::EscapeBehavior::CloseWindow;
        fixture.dispatcher->dispatch(ViewerCommand::ExitFullscreen);
        ok &= check(!fixture.window.isVisible(), "Escape set to close closes the window");
    }
    return ok;
}

bool pageStepsFollowTheBoundaryPolicy()
{
    bool ok = true;
    ketupaview::ViewerPreferences preferences;
    preferences.folderPageBoundary = NavigationBoundary::Stop;
    preferences.archivePageBoundary = NavigationBoundary::Wrap;
    ok &= check(ketupaview::ui::pageBoundaryFor(preferences, false) == NavigationBoundary::Stop &&
                    ketupaview::ui::pageBoundaryFor(preferences, true) == NavigationBoundary::Wrap,
                "the folder and archive boundaries apply to their sources");

    Fixture fixture;
    fixture.preferences.folderPageBoundary = NavigationBoundary::Stop;
    fixture.preferences.archivePageBoundary = NavigationBoundary::Wrap;
    fixture.showPage(1);
    fixture.dispatcher->dispatch(ViewerCommand::NextPage, std::nullopt,
                                 QStringLiteral("keyboard"));
    ok &= check(fixture.requests.size() == 1 && fixture.requests.front() == page(2),
                "NextPage requests the next page");

    fixture.showPage(2);
    fixture.navigationCommands->navigatePage(true);
    ok &= check(fixture.requests.empty(), "a folder with the Stop boundary stops at the end");
    ok &= check(fixture.toasts == QStringList{QStringLiteral("Last image")},
                "stopping at the last page is announced");

    fixture.showPage(2);
    fixture.archive = true;
    fixture.navigationCommands->navigatePage(true);
    ok &= check(fixture.requests.size() == 1 && fixture.requests.front() == page(0),
                "an archive with the Wrap boundary wraps to the first page");
    ok &= check(fixture.toasts.isEmpty(), "a wrap is not announced");

    fixture.archive = false;
    fixture.showPage(1);
    fixture.navigationCommands->navigateToBoundary(false);
    ok &= check(fixture.requests.size() == 1 && fixture.requests.front() == page(0),
                "navigateToBoundary jumps to the first page");
    ok &= check(fixture.toasts == QStringList{QStringLiteral("First image")},
                "reaching the first page with the Stop boundary is announced");

    fixture.showPage(1);
    fixture.navigationCommands->navigateToIndex(2, QStringLiteral("seek_page"),
                                                QStringLiteral("media_controls"));
    ok &= check(fixture.requests.size() == 1 && fixture.requests.front() == page(2),
                "navigateToIndex requests the chosen page");
    return ok;
}

bool collectionStepsStopTheSlideshow()
{
    Fixture fixture;
    fixture.showPage(0);
    fixture.dispatcher->dispatch(ViewerCommand::NextCollection, std::nullopt,
                                 QStringLiteral("keyboard"));
    bool ok = check(fixture.slideshowStops == 1, "a collection step stops the slideshow");
    ok &= check(fixture.collectionOperations.size() == 1,
                "the collection the step opens will be named");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = true;
    ok &= viewCommandsChangeTheCanvas();
    ok &= openDialogsTraceAfterTheDialog();
    ok &= escapeFollowsThePreference();
    ok &= pageStepsFollowTheBoundaryPolicy();
    ok &= collectionStepsStopTheSlideshow();
    return ok ? 0 : 1;
}
