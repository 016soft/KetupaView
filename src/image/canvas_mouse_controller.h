#pragma once

#include "core/viewer_command.h"
#include "core/viewer_preferences.h"

#include <QMap>
#include <QPoint>
#include <QPointF>

#include <functional>
#include <optional>

class QMouseEvent;
class QTimer;
class QWheelEvent;
class QWidget;

namespace ketupaview::ui {

// Mouse interaction on the image canvas. It maps buttons, side clicks,
// double clicks and the wheel to the configured MouseActions (see
// canvas_mouse_mapping.h), dispatches their ViewerCommands, and runs the
// drags itself: panning the image, or moving the window when the image is
// not zoomed (or there is no image) and that preference is on.
//
// For video frames (when click-to-pause is on), a left click that does not
// drag toggles pause when the clicked input is bound to Pan or to nothing.
// Such a press does not start the window move at once: the native move
// takes over the pointer and the release would never arrive, so the move
// starts only once the pointer has travelled the drag distance. A click is
// confirmed after the double-click interval when a double click is bound,
// so double-clicking (for example to go full screen) does not pause.
// Clicks that reach the canvas from a child control (the media control
// panel's background, labels or margins) are never video clicks.
//
// The wheel runs its action once per full notch. High-resolution wheels and
// touchpads report a notch as several small events, which are added up;
// quick notches reported as one event run the action once for each. A pause
// or a change of direction drops an unfinished notch.
//
// Each event handler returns true when it consumed the event; the canvas
// then accepts it, otherwise it passes the event to QWidget.
class CanvasMouseController final {
public:
    // What the controller needs from the canvas it serves.
    struct Host final {
        std::function<bool()> hasImage;
        // The user zoomed since the image was shown, so a left drag pans
        // instead of moving the window (with panning after zoom enabled).
        std::function<bool()> zoomUsed;
        std::function<bool()> showingVideoFrames;
        // A child widget (such as the media controls) is under the position;
        // its unhandled clicks propagate to the canvas.
        std::function<bool(QPointF)> childWidgetAt;
        // Pans the image by a widget-pixel delta and repaints.
        std::function<void(QPointF)> panBy;
    };

    // A longer gap between wheel events drops an unfinished notch.
    static constexpr quint64 WheelPauseMilliseconds = 400;

    CanvasMouseController(QWidget &canvas, Host host);

    void setCommandDispatcher(
        std::function<void(ketupaview::ViewerCommand, std::optional<QPointF>)> dispatcher);
    // Overrides Qt's native top-level move request when testing or embedding.
    void setSystemMoveHandler(std::function<bool()> handler);
    void setMouseActions(QMap<int, ketupaview::MouseAction> actions);
    void setMoveWindowByDraggingImage(bool enabled) noexcept;
    void setEnableImagePanningAfterZoom(bool enabled) noexcept;
    void setVideoClickHandler(std::function<void()> handler);
    // Off: clicks never pause a video, and a left drag moves the window (or
    // pans) from the press as for images.
    void setPauseVideoOnClick(bool enabled) noexcept;

    [[nodiscard]] bool press(const QMouseEvent &event);
    [[nodiscard]] bool doubleClick(const QMouseEvent &event);
    [[nodiscard]] bool move(const QMouseEvent &event);
    [[nodiscard]] bool release(const QMouseEvent &event);
    [[nodiscard]] bool wheel(const QWheelEvent &event);

private:
    [[nodiscard]] ketupaview::MouseAction actionFor(ketupaview::MouseInput input) const;
    [[nodiscard]] bool performAction(ketupaview::MouseInput input, const QPointF &position);
    [[nodiscard]] bool startPanDrag(ketupaview::MouseInput input, const QPointF &position);
    // Moves the window when an empty canvas is dragged (no image to pan).
    [[nodiscard]] bool startEmptyCanvasWindowDrag();
    [[nodiscard]] bool startSystemWindowMove();
    // Starts the window move held back by a possible video click.
    void startPendingWindowMove();
    void endDrag();
    void cancelVideoClick();

    QWidget &canvas_;
    Host host_;
    std::function<void(ketupaview::ViewerCommand, std::optional<QPointF>)> commandDispatcher_;
    std::function<bool()> systemMoveHandler_;
    std::function<void()> videoClickHandler_;
    QMap<int, ketupaview::MouseAction> mouseActions_;
    bool moveWindowByDraggingImage_ = false;
    bool enableImagePanningAfterZoom_ = true;
    bool pauseVideoOnClick_ = true;

    // Wheel travel since the last full notch, in QWheelEvent angle units.
    int wheelDistance_ = 0;
    quint64 lastWheelTimestamp_ = 0;

    // The drag in progress, if any.
    bool dragging_ = false;
    bool movingWindow_ = false;
    Qt::MouseButton draggingButton_ = Qt::LeftButton;
    QPointF lastPanPosition_;
    QPointF dragStartGlobalPosition_;
    QPoint dragStartWindowPosition_;

    // Set by a left press that may become a video click; global positions,
    // because dragging the window by the image keeps the local position.
    bool videoClickPending_ = false;
    QPointF videoClickPressPosition_;
    // A left drag that should move the window, held back until the pointer
    // leaves the click distance (see the class comment).
    bool windowMovePending_ = false;
    // Delays a click while a double click may still follow.
    QTimer *videoClickTimer_ = nullptr;
};

} // namespace ketupaview::ui
