#pragma once

#include "performance/navigation_performance.h"

#include "core/viewer_command.h"
#include "core/viewer_preferences.h"

#include <QObject>
#include <QPointF>
#include <QString>

#include <functional>
#include <optional>

class ImageCanvas;
class QWidget;

namespace ketupaview::ui {

class NavigationCommands;

// Runs the viewer commands that keys, mouse bindings, menus and the media
// controls send. It owns each command's navigation-trace operation (begun
// here, or after an open dialog closes, and completed here unless the work
// it starts completes it), the view commands on the canvas (zoom steps
// anchored at the pointer, fit, rotation, flips), the fullscreen and Escape
// behaviour of the window, and hands page and collection steps to
// NavigationCommands. Work that needs the window's other components goes
// through Actions.
class ViewerCommandDispatcher final : public QObject {
public:
    struct Actions final {
        // Asks for an image file (OpenImage) or a folder (OpenFolder); an
        // empty path when the dialog was cancelled.
        std::function<QString(ViewerCommand)> askForSource;
        std::function<void(const QString &path, NavigationOperationId, const QString &input)>
            openSource;
        std::function<void()> openAsNewInstance;
        std::function<void()> closeCurrentSource;
        std::function<void()> editPreferences;
        std::function<void(NavigationOperationId)> deleteCurrentFile;
        std::function<void()> showThumbnails;
        // Zoom, fit or rotation changed: the status shows the new values.
        std::function<void()> viewChanged;
        // The window entered or left fullscreen.
        std::function<void()> windowStateChanged;
    };

    // The zoom step of ZoomIn and ZoomOut.
    static constexpr double ZoomStep = 1.2;

    // `window`, `canvas`, `navigation` and `preferences` must outlive this
    // object; preferences are read on each command.
    ViewerCommandDispatcher(QWidget &window, ImageCanvas &canvas, NavigationCommands &navigation,
                            const ViewerPreferences &preferences, Actions actions,
                            QObject *parent = nullptr);

    // `pointerPosition` (canvas coordinates) anchors a zoom from the mouse;
    // `input` names the source in the trace ("keyboard", "mouse", ...).
    void dispatch(ViewerCommand command, std::optional<QPointF> pointerPosition = std::nullopt,
                  const QString &input = QStringLiteral("unknown"));

private:
    void openSourceFromDialog(ViewerCommand command, const QString &input);
    // Fit, zoom, rotation and flips; false for any other command.
    bool runViewCommand(ViewerCommand command, std::optional<QPointF> pointerPosition);
    void toggleFullscreen();
    void exitFullscreen();
    static void call(const std::function<void()> &action);

    QWidget &window_;
    ImageCanvas &canvas_;
    NavigationCommands &navigation_;
    const ViewerPreferences &preferences_;
    Actions actions_;
};

} // namespace ketupaview::ui
