#include "viewer_command_dispatcher.h"

#include "viewer_command_trace.h"
#include "image/image_canvas.h"
#include "navigation/navigation_commands.h"
#include "performance/navigation_trace_session.h"

#include <QWidget>

#include <utility>

namespace ketupaview::ui {

ViewerCommandDispatcher::ViewerCommandDispatcher(QWidget &window, ImageCanvas &canvas,
                                                 NavigationCommands &navigation,
                                                 const ViewerPreferences &preferences,
                                                 Actions actions, QObject *parent)
    : QObject(parent)
    , window_(window)
    , canvas_(canvas)
    , navigation_(navigation)
    , preferences_(preferences)
    , actions_(std::move(actions))
{
}

void ViewerCommandDispatcher::call(const std::function<void()> &action)
{
    if (action) {
        action();
    }
}

void ViewerCommandDispatcher::dispatch(ViewerCommand command,
                                       std::optional<QPointF> pointerPosition,
                                       const QString &input)
{
    const NavigationOperationId operationId =
        viewerCommandTracesAfterDialog(command)
            ? 0
            : NavigationTraceSession::beginCommand(viewerCommandTraceName(command), input);
    // View commands need no video special case: the canvas draws video frames.
    if (!runViewCommand(command, pointerPosition)) {
        switch (command) {
        case ViewerCommand::OpenImage:
        case ViewerCommand::OpenFolder: openSourceFromDialog(command, input); break;
        case ViewerCommand::OpenAsNewInstance: call(actions_.openAsNewInstance); break;
        case ViewerCommand::CloseCurrentSource: call(actions_.closeCurrentSource); break;
        case ViewerCommand::OpenPreferences: call(actions_.editPreferences); break;
        case ViewerCommand::DeleteCurrentFile:
            if (actions_.deleteCurrentFile) {
                actions_.deleteCurrentFile(operationId);
            }
            break;
        case ViewerCommand::PreviousPage: navigation_.navigatePage(false, operationId); break;
        case ViewerCommand::NextPage: navigation_.navigatePage(true, operationId); break;
        case ViewerCommand::PreviousCollection:
            navigation_.navigateCollection(false, operationId, input);
            break;
        case ViewerCommand::NextCollection:
            navigation_.navigateCollection(true, operationId, input);
            break;
        case ViewerCommand::ShowThumbnails: call(actions_.showThumbnails); break;
        case ViewerCommand::ToggleFullscreen: toggleFullscreen(); break;
        case ViewerCommand::ExitFullscreen: exitFullscreen(); break;
        // Handled by runViewCommand(). Listed so that a new command without
        // a case here is a compiler warning (-Wswitch), not silently ignored.
        case ViewerCommand::FitToWindow:
        case ViewerCommand::FitToWidth:
        case ViewerCommand::ActualSize:
        case ViewerCommand::ZoomIn:
        case ViewerCommand::ZoomOut:
        case ViewerCommand::RotateClockwise:
        case ViewerCommand::RotateCounterClockwise:
        case ViewerCommand::FlipHorizontal:
        case ViewerCommand::FlipVertical: break;
        }
    }
    if (!viewerCommandCompletesOwnTrace(command)) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Success);
    }
}

void ViewerCommandDispatcher::openSourceFromDialog(ViewerCommand command, const QString &input)
{
    const QString path = actions_.askForSource ? actions_.askForSource(command) : QString();
    // Begun after the dialog closed, so time spent in the picker is not measured.
    const NavigationOperationId openOperation =
        NavigationTraceSession::beginCommand(viewerCommandTraceName(command), input);
    if (!path.isEmpty() && actions_.openSource) {
        actions_.openSource(path, openOperation, input);
    } else {
        NavigationTraceSession::completeOperation(openOperation, TraceOutcome::Cancelled);
    }
}

bool ViewerCommandDispatcher::runViewCommand(ViewerCommand command,
                                             std::optional<QPointF> pointerPosition)
{
    bool viewChanged = true;
    switch (command) {
    case ViewerCommand::FitToWindow: canvas_.fitToWindow(); break;
    case ViewerCommand::FitToWidth: canvas_.fitToWidth(); break;
    case ViewerCommand::ActualSize: canvas_.showActualSize(); break;
    case ViewerCommand::ZoomIn:
    case ViewerCommand::ZoomOut: {
        const bool zoomIn = command == ViewerCommand::ZoomIn;
        if (pointerPosition) {
            canvas_.zoomAt(*pointerPosition, zoomIn ? ZoomStep : 1.0 / ZoomStep);
        } else {
            zoomIn ? canvas_.zoomIn() : canvas_.zoomOut();
        }
        break;
    }
    case ViewerCommand::RotateClockwise: canvas_.rotateBy(90); break;
    case ViewerCommand::RotateCounterClockwise: canvas_.rotateBy(-90); break;
    // A flip changes neither zoom nor size: the status stays as it is.
    case ViewerCommand::FlipHorizontal: canvas_.flipHorizontal(); viewChanged = false; break;
    case ViewerCommand::FlipVertical: canvas_.flipVertical(); viewChanged = false; break;
    default: return false;
    }
    if (viewChanged) {
        call(actions_.viewChanged);
    }
    return true;
}

void ViewerCommandDispatcher::toggleFullscreen()
{
    window_.isFullScreen() ? window_.showNormal() : window_.showFullScreen();
    call(actions_.windowStateChanged);
}

void ViewerCommandDispatcher::exitFullscreen()
{
    // Escape: closes the window, leaves fullscreen, or does nothing.
    if (preferences_.escapeBehavior == EscapeBehavior::CloseWindow) {
        window_.close();
    } else if (preferences_.escapeBehavior == EscapeBehavior::ExitFullscreen &&
               window_.isFullScreen()) {
        window_.showNormal();
        call(actions_.windowStateChanged);
    }
}

} // namespace ketupaview::ui
