#include "canvas_mouse_controller.h"

#include "canvas_mouse_mapping.h"

#include <QApplication>
#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>
#include <QWindow>

#include <cstdlib>
#include <utility>

namespace ketupaview::ui {
namespace {

std::optional<ketupaview::MouseInput> sideButtonInput(Qt::MouseButton button)
{
    switch (button) {
    case Qt::BackButton: return ketupaview::MouseInput::BackButton;
    case Qt::ForwardButton: return ketupaview::MouseInput::ForwardButton;
    default: return std::nullopt;
    }
}

} // namespace

CanvasMouseController::CanvasMouseController(QWidget &canvas, Host host)
    : canvas_(canvas)
    , host_(std::move(host))
    , mouseActions_(ketupaview::ViewerPreferences::defaults().mouseActions)
    , videoClickTimer_(new QTimer(&canvas))
{
    videoClickTimer_->setSingleShot(true);
    QObject::connect(videoClickTimer_, &QTimer::timeout, &canvas, [this] {
        if (videoClickHandler_ && pauseVideoOnClick_ && host_.showingVideoFrames()) {
            videoClickHandler_();
        }
    });
}

void CanvasMouseController::setCommandDispatcher(
    std::function<void(ketupaview::ViewerCommand, std::optional<QPointF>)> dispatcher)
{
    commandDispatcher_ = std::move(dispatcher);
}

void CanvasMouseController::setSystemMoveHandler(std::function<bool()> handler)
{
    systemMoveHandler_ = std::move(handler);
}

void CanvasMouseController::setMouseActions(QMap<int, ketupaview::MouseAction> actions)
{
    mouseActions_ = std::move(actions);
}

void CanvasMouseController::setMoveWindowByDraggingImage(bool enabled) noexcept
{
    moveWindowByDraggingImage_ = enabled;
}

void CanvasMouseController::setEnableImagePanningAfterZoom(bool enabled) noexcept
{
    enableImagePanningAfterZoom_ = enabled;
}

void CanvasMouseController::setVideoClickHandler(std::function<void()> handler)
{
    videoClickHandler_ = std::move(handler);
}

void CanvasMouseController::setPauseVideoOnClick(bool enabled) noexcept
{
    pauseVideoOnClick_ = enabled;
    if (!enabled) {
        cancelVideoClick();
    }
}

bool CanvasMouseController::press(const QMouseEvent &event)
{
    if (const auto input = sideButtonInput(event.button())) {
        (void)performAction(*input, event.position());
        return true;
    }
    switch (event.button()) {
    case Qt::LeftButton: {
        dragStartGlobalPosition_ = event.globalPosition();
        dragStartWindowPosition_ = canvas_.window()->pos();
        const ketupaview::MouseInput clickInput =
            leftClickInput(event.position().x(), canvas_.width());
        const ketupaview::MouseAction action = actionFor(clickInput);
        windowMovePending_ = false;
        videoClickPending_ = pauseVideoOnClick_ && videoClickHandler_ &&
                             host_.showingVideoFrames() &&
                             !(host_.childWidgetAt && host_.childWidgetAt(event.position())) &&
                             (action == ketupaview::MouseAction::None ||
                              action == ketupaview::MouseAction::Pan);
        videoClickPressPosition_ = event.globalPosition();
        if (performAction(clickInput, event.position())) {
            return true;
        }
        if (!host_.hasImage()) {
            return moveWindowByDraggingImage_ && startEmptyCanvasWindowDrag();
        }
        // An unbound side-zone click falls back to the plain left button.
        return performAction(ketupaview::MouseInput::LeftButton, event.position());
    }
    case Qt::MiddleButton:
        return performAction(ketupaview::MouseInput::MiddleButton, event.position());
    case Qt::RightButton:
        return performAction(ketupaview::MouseInput::RightButton, event.position());
    default:
        return false;
    }
}

bool CanvasMouseController::doubleClick(const QMouseEvent &event)
{
    if (const auto input = sideButtonInput(event.button())) {
        (void)performAction(*input, event.position());
        return true;
    }
    // The first press may have started a drag or a video click; a double
    // click ends both. OpenHandCursor could persist over child controls and
    // fail to return to the arrow, so the normal cursor is kept.
    endDrag();
    cancelVideoClick();
    return performAction(ketupaview::MouseInput::DoubleClick, event.position());
}

bool CanvasMouseController::move(const QMouseEvent &event)
{
    if (videoClickPending_ && (event.buttons() & Qt::LeftButton) &&
        (event.globalPosition() - videoClickPressPosition_).manhattanLength() >=
            QApplication::startDragDistance()) {
        // Past the click distance: a drag, not a click.
        videoClickPending_ = false;
        if (windowMovePending_) {
            startPendingWindowMove();
            return true;
        }
    }
    if (!dragging_) {
        return false;
    }
    if (movingWindow_) {
        canvas_.window()->move(dragStartWindowPosition_ +
                               (event.globalPosition() - dragStartGlobalPosition_).toPoint());
        return true;
    }
    host_.panBy(event.position() - lastPanPosition_);
    lastPanPosition_ = event.position();
    return true;
}

bool CanvasMouseController::release(const QMouseEvent &event)
{
    if (event.button() == Qt::LeftButton) {
        windowMovePending_ = false;
    }
    if (event.button() == Qt::LeftButton && videoClickPending_) {
        videoClickPending_ = false;
        const bool clicked =
            (event.globalPosition() - videoClickPressPosition_).manhattanLength() <
            QApplication::startDragDistance();
        if (clicked && videoClickHandler_ && host_.showingVideoFrames()) {
            if (actionFor(ketupaview::MouseInput::DoubleClick) == ketupaview::MouseAction::None) {
                videoClickHandler_();
            } else if (videoClickTimer_->isActive()) {
                // A second click that Qt did not report as a double click
                // (it moved too far): two toggles cancel out.
                videoClickTimer_->stop();
            } else {
                videoClickTimer_->start(QApplication::doubleClickInterval());
            }
        }
    }
    if (dragging_ && event.button() == draggingButton_) {
        endDrag();
        return true;
    }
    return false;
}

bool CanvasMouseController::wheel(const QWheelEvent &event)
{
    const int delta = event.angleDelta().y();
    if (!host_.hasImage() || delta == 0) {
        return false;
    }
    const ketupaview::MouseInput input = delta > 0 ? ketupaview::MouseInput::WheelUp
                                                   : ketupaview::MouseInput::WheelDown;
    if (actionFor(input) == ketupaview::MouseAction::None) {
        wheelDistance_ = 0;
        return false;
    }
    // The event's own time, so events that waited for a busy GUI thread keep
    // their real spacing. A clock that wrapped around also counts as a pause.
    const bool paused = event.timestamp() - lastWheelTimestamp_ > WheelPauseMilliseconds;
    lastWheelTimestamp_ = event.timestamp();
    const bool reversed = (delta > 0) != (wheelDistance_ > 0);
    if (paused || reversed) {
        wheelDistance_ = 0;
    }
    wheelDistance_ += delta;
    const int notches = wheelDistance_ / QWheelEvent::DefaultDeltasPerStep;
    wheelDistance_ %= QWheelEvent::DefaultDeltasPerStep;
    for (int notch = 0; notch < std::abs(notches); ++notch) {
        if (!performAction(input, event.position())) {
            return false;
        }
    }
    // Part of a notch is consumed too: it counts towards the next step.
    return true;
}

ketupaview::MouseAction CanvasMouseController::actionFor(ketupaview::MouseInput input) const
{
    return mouseActions_.value(static_cast<int>(input), ketupaview::MouseAction::None);
}

bool CanvasMouseController::performAction(ketupaview::MouseInput input,
                                          const QPointF &position)
{
    const ketupaview::MouseAction action = actionFor(input);
    if (action == ketupaview::MouseAction::None) {
        return false;
    }
    if (action == ketupaview::MouseAction::Pan) {
        return startPanDrag(input, position);
    }
    if (!commandDispatcher_) {
        return false;
    }
    const std::optional<ketupaview::ViewerCommand> command = viewerCommandForMouseAction(action);
    if (!command) {
        return false;
    }
    commandDispatcher_(*command, position);
    return true;
}

bool CanvasMouseController::startPanDrag(ketupaview::MouseInput input, const QPointF &position)
{
    if (!host_.hasImage()) {
        return false;
    }
    const std::optional<Qt::MouseButton> dragButton = panDragButton(input);
    if (!dragButton) {
        return false;
    }
    draggingButton_ = *dragButton;
    // Until the user zooms, a left drag moves the window when that is enabled.
    movingWindow_ = moveWindowByDraggingImage_ && draggingButton_ == Qt::LeftButton &&
                    !(enableImagePanningAfterZoom_ && host_.zoomUsed());
    if (movingWindow_ && videoClickPending_) {
        // Wait: this press may be a click that pauses the video.
        movingWindow_ = false;
        dragging_ = false;
        windowMovePending_ = true;
        return true;
    }
    if (movingWindow_ && startSystemWindowMove()) {
        // The window manager runs the move; no drag to track here.
        movingWindow_ = false;
        dragging_ = false;
        return true;
    }
    dragging_ = true;
    lastPanPosition_ = position;
    canvas_.setCursor(Qt::ClosedHandCursor);
    return true;
}

bool CanvasMouseController::startEmptyCanvasWindowDrag()
{
    if (startSystemWindowMove()) {
        return true;
    }
    draggingButton_ = Qt::LeftButton;
    dragging_ = true;
    movingWindow_ = true;
    canvas_.setCursor(Qt::ClosedHandCursor);
    return true;
}

bool CanvasMouseController::startSystemWindowMove()
{
    if (systemMoveHandler_) {
        return systemMoveHandler_();
    }
    QWidget *topLevel = canvas_.window();
    QWindow *handle = topLevel != nullptr ? topLevel->windowHandle() : nullptr;
    return handle != nullptr && handle->startSystemMove();
}

void CanvasMouseController::startPendingWindowMove()
{
    windowMovePending_ = false;
    if (startSystemWindowMove()) {
        return;
    }
    // Without a native move, follow the pointer from the original press.
    draggingButton_ = Qt::LeftButton;
    dragging_ = true;
    movingWindow_ = true;
    canvas_.setCursor(Qt::ClosedHandCursor);
}

void CanvasMouseController::cancelVideoClick()
{
    videoClickPending_ = false;
    videoClickTimer_->stop();
}

void CanvasMouseController::endDrag()
{
    dragging_ = false;
    movingWindow_ = false;
    canvas_.setCursor(Qt::ArrowCursor);
}

} // namespace ketupaview::ui
