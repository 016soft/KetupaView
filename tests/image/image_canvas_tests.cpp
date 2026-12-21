#include "image/canvas_mouse_mapping.h"
#include "image/image_animation.h"
#include "image/image_canvas.h"
#include "performance/navigation_performance.h"

#include <QApplication>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QCoreApplication>
#include <QImage>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QWidget>

#include <iostream>
#include <vector>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return condition;
}

void drag(ImageCanvas &canvas, const QPointF &start, const QPointF &delta)
{
    const QPointF globalStart(canvas.mapToGlobal(start.toPoint()));
    QMouseEvent press(QEvent::MouseButtonPress, start, globalStart, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &press);

    const QPointF end = start + delta;
    const QPointF globalEnd = globalStart + delta;
    QMouseEvent move(QEvent::MouseMove, end, globalEnd, Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, end, globalEnd, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &release);
    QCoreApplication::processEvents();
}

void sendButton(ImageCanvas &canvas, QEvent::Type type, const QPointF &position,
                Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, position, canvas.mapToGlobal(position), button, buttons,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &event);
}

} // namespace

// Side-zone clicks, the fallback from an unbound side zone to the left
// button, wheel actions, and a drag that only its own button ends
// (CanvasMouseController).
bool sideClicksWheelAndDragButtons()
{
    using ketupaview::MouseInput;
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    canvas.setSystemMoveHandler([] { return false; });
    // A gradient, so any pan changes what the 400x300 view shows.
    QImage image(800, 600, QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.setPixel(x, y, qRgb(x % 256, y % 256, 128));
        }
    }
    window.show();
    QCoreApplication::processEvents();
    canvas.setImage(image);
    canvas.showActualSize();
    std::vector<ketupaview::ViewerCommand> commands;
    canvas.setCommandDispatcher(
        [&commands](ketupaview::ViewerCommand command, std::optional<QPointF>) {
            commands.push_back(command);
        });
    auto actions = ketupaview::ViewerPreferences::defaults().mouseActions;
    actions[static_cast<int>(MouseInput::LeftSideClick)] = ketupaview::MouseAction::PreviousPage;
    actions[static_cast<int>(MouseInput::RightSideClick)] = ketupaview::MouseAction::None;
    actions[static_cast<int>(MouseInput::WheelUp)] = ketupaview::MouseAction::ZoomIn;
    actions[static_cast<int>(MouseInput::MiddleButton)] = ketupaview::MouseAction::Pan;
    canvas.setMouseActions(actions);

    const QPointF leftZone(10, 150);
    sendButton(canvas, QEvent::MouseButtonPress, leftZone, Qt::LeftButton, Qt::LeftButton);
    sendButton(canvas, QEvent::MouseButtonRelease, leftZone, Qt::NoButton, Qt::NoButton);
    bool ok = check(commands == std::vector{ketupaview::ViewerCommand::PreviousPage},
                    "a left side-zone click dispatches its own action");

    const QPointF rightZone(395, 150);
    sendButton(canvas, QEvent::MouseButtonPress, rightZone, Qt::LeftButton, Qt::LeftButton);
    ok &= check(canvas.cursor().shape() == Qt::ClosedHandCursor,
                "an unbound side zone falls back to the left button's Pan");
    sendButton(canvas, QEvent::MouseButtonRelease, rightZone, Qt::LeftButton, Qt::NoButton);
    ok &= check(canvas.cursor().shape() == Qt::ArrowCursor, "releasing the left button ends the pan");

    QWheelEvent wheelUp(QPointF(200, 150), canvas.mapToGlobal(QPointF(200, 150)), QPoint(),
                        QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                        false);
    QCoreApplication::sendEvent(&canvas, &wheelUp);
    ok &= check(wheelUp.isAccepted() && commands.back() == ketupaview::ViewerCommand::ZoomIn,
                "the wheel dispatches its configured action");

    const QPointF center(200, 150);
    sendButton(canvas, QEvent::MouseButtonPress, center, Qt::MiddleButton, Qt::MiddleButton);
    sendButton(canvas, QEvent::MouseButtonRelease, center, Qt::LeftButton, Qt::MiddleButton);
    ok &= check(canvas.cursor().shape() == Qt::ClosedHandCursor,
                "another button's release does not end a middle-button pan");
    const QImage beforeMiddlePan = canvas.grab().toImage();
    QMouseEvent move(QEvent::MouseMove, center + QPointF(25, 15),
                     canvas.mapToGlobal(center + QPointF(25, 15)), Qt::NoButton,
                     Qt::MiddleButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &move);
    ok &= check(canvas.grab().toImage() != beforeMiddlePan, "a middle-button drag pans the image");
    sendButton(canvas, QEvent::MouseButtonRelease, center, Qt::MiddleButton, Qt::NoButton);
    ok &= check(canvas.cursor().shape() == Qt::ArrowCursor,
                "releasing the middle button ends its pan");
    return ok;
}

// The canvas delegates its mouse rules to canvas_mouse_mapping; pin them.
bool mouseMappingRules()
{
    using ketupaview::MouseAction;
    using ketupaview::MouseInput;
    using ketupaview::ViewerCommand;
    bool ok = check(ketupaview::ui::leftClickInput(11.9, 100) == MouseInput::LeftSideClick &&
                        ketupaview::ui::leftClickInput(12.0, 100) == MouseInput::LeftButton &&
                        ketupaview::ui::leftClickInput(87.9, 100) == MouseInput::LeftButton &&
                        ketupaview::ui::leftClickInput(88.0, 100) == MouseInput::RightSideClick,
                    "left clicks use 12% side zones on both edges");
    ok &= check(ketupaview::ui::panDragButton(MouseInput::RightSideClick) == Qt::LeftButton &&
                    ketupaview::ui::panDragButton(MouseInput::MiddleButton) == Qt::MiddleButton &&
                    ketupaview::ui::panDragButton(MouseInput::BackButton) == Qt::BackButton &&
                    !ketupaview::ui::panDragButton(MouseInput::WheelUp) &&
                    !ketupaview::ui::panDragButton(MouseInput::DoubleClick),
                "pan drags end on the starting button; wheel and double-click cannot pan");
    bool commandsMapped = !ketupaview::ui::viewerCommandForMouseAction(MouseAction::None) &&
                          !ketupaview::ui::viewerCommandForMouseAction(MouseAction::Pan);
    for (int value = static_cast<int>(MouseAction::OpenImage);
         value <= static_cast<int>(MouseAction::FlipVertical); ++value) {
        commandsMapped &= ketupaview::ui::viewerCommandForMouseAction(
                              static_cast<MouseAction>(value))
                              .has_value();
    }
    commandsMapped &= ketupaview::ui::viewerCommandForMouseAction(MouseAction::NextCollection) ==
                          ViewerCommand::NextCollection &&
                      ketupaview::ui::viewerCommandForMouseAction(MouseAction::FlipVertical) ==
                          ViewerCommand::FlipVertical;
    ok &= check(commandsMapped, "every dispatchable mouse action maps to its viewer command");
    return ok;
}

// Run under QT_SCALE_FACTOR=2 by CTest: the high-quality downscale must target
// device pixels, otherwise Qt upscales a logical-size result and blurs it.
bool highDpiDownscaleTargetsDevicePixels()
{
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    window.show();
    QCoreApplication::processEvents();
    const qreal ratio = canvas.devicePixelRatioF();
    QImage source(1600, 1200, QImage::Format_RGB32);
    source.fill(Qt::darkGreen);
    canvas.setImage(std::move(source), 0, QStringLiteral("hidpi-source"));
    canvas.fitToWindow();
    canvas.grab();
    const QSize expected(qRound(1600 * canvas.zoomScale() * ratio),
                         qRound(1200 * canvas.zoomScale() * ratio));
    bool ok = check(ratio >= 2.0, "HiDPI test runs with a device pixel ratio of at least 2");
    ok &= check(canvas.lastHighQualityRescaleSize() == expected,
                "high-quality downscale renders at device-pixel resolution");
    return ok;
}

// Interactive zoom must not run a full-resolution smooth rescale on every
// wheel step; the exact rescale is deferred until the zoom settles.
bool interactiveZoomDefersHighQualityRescale()
{
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    window.show();
    QCoreApplication::processEvents();
    QImage source(4000, 3000, QImage::Format_RGB32);
    source.fill(Qt::darkCyan);
    canvas.setImage(std::move(source), 0, QStringLiteral("interactive-source"));
    canvas.fitToWindow();
    canvas.grab();
    const int afterFirstPaint = canvas.highQualityRescaleCount();
    for (int step = 0; step < 5; ++step) {
        canvas.zoomAt(QPointF(200, 150), 1.2);
        canvas.grab();
    }
    const int duringInteraction = canvas.highQualityRescaleCount();
    QElapsedTimer settle;
    settle.start();
    while (canvas.highQualityRescaleCount() == duringInteraction && settle.elapsed() < 2000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        canvas.grab();
    }
    const QSize expected(qRound(4000 * canvas.zoomScale() * canvas.devicePixelRatioF()),
                         qRound(3000 * canvas.zoomScale() * canvas.devicePixelRatioF()));
    bool ok = check(afterFirstPaint == 1,
                    "the first paint of a new image renders high quality immediately");
    ok &= check(duringInteraction == afterFirstPaint,
                "zoom steps reuse the previous scaled image instead of rescaling synchronously");
    ok &= check(canvas.highQualityRescaleCount() == afterFirstPaint + 1 &&
                    canvas.lastHighQualityRescaleSize() == expected,
                "one exact high-quality rescale runs after the zoom settles");
    return ok;
}

// Scrolling quickly through large images replaces the canvas image several
// times a second. A full-resolution smooth rescale on the GUI thread for each
// of them stalls the scroll, so only the image navigation stops on gets one.
bool rapidNavigationDefersHighQualityRescale()
{
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    window.show();
    QCoreApplication::processEvents();
    const auto largeImage = [](Qt::GlobalColor color) {
        QImage image(4000, 3000, QImage::Format_RGB32);
        image.fill(color);
        return image;
    };
    const auto waitForRescale = [&canvas](int previousCount) {
        QElapsedTimer settle;
        settle.start();
        while (canvas.highQualityRescaleCount() == previousCount && settle.elapsed() < 2000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            canvas.grab();
        }
    };

    canvas.setImage(largeImage(Qt::darkCyan), 0, QStringLiteral("rapid-a"));
    canvas.grab();
    const int afterFirstImage = canvas.highQualityRescaleCount();
    canvas.setImage(largeImage(Qt::darkRed), 0, QStringLiteral("rapid-b"));
    canvas.grab();
    canvas.setImage(largeImage(Qt::darkGreen), 0, QStringLiteral("rapid-c"));
    canvas.grab();
    const int duringRapidNavigation = canvas.highQualityRescaleCount();
    waitForRescale(duringRapidNavigation);
    const QSize expected(qRound(4000 * canvas.zoomScale() * canvas.devicePixelRatioF()),
                         qRound(3000 * canvas.zoomScale() * canvas.devicePixelRatioF()));
    bool ok = check(afterFirstImage == 1,
                    "an image shown after a pause renders high quality immediately");
    ok &= check(duringRapidNavigation == afterFirstImage,
                "images replaced in quick succession skip the synchronous rescale");
    ok &= check(canvas.highQualityRescaleCount() == afterFirstImage + 1 &&
                    canvas.lastHighQualityRescaleSize() == expected,
                "the image navigation stops on gets one exact rescale once it settles");

    QElapsedTimer pause;
    pause.start();
    while (pause.elapsed() < 700) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    const int beforePause = canvas.highQualityRescaleCount();
    canvas.setImage(largeImage(Qt::darkBlue), 0, QStringLiteral("rapid-d"));
    canvas.grab();
    ok &= check(canvas.highQualityRescaleCount() == beforePause + 1,
                "after a pause, the next image renders high quality immediately again");
    return ok;
}

// Frame durations of 0-10 ms are a common encoder artifact. Browsers play
// them at 100 ms; honouring them literally decoded a full frame every
// millisecond on the GUI thread.
bool shortAnimationFrameDelaysAreClamped()
{
    bool ok = check(animationFrameDelayMilliseconds(0) == 100 &&
                        animationFrameDelayMilliseconds(1) == 100 &&
                        animationFrameDelayMilliseconds(10) == 100,
                    "animation frames of 10 ms or less play at 100 ms");
    ok &= check(animationFrameDelayMilliseconds(11) == 11 &&
                    animationFrameDelayMilliseconds(250) == 250,
                "longer animation frame durations are kept");
    return ok;
}

// Each animation frame replaces the canvas pixels. Re-running the exact
// full-resolution smooth downscale for every frame blocks the GUI thread, so
// playback must draw frames with painter smoothing instead.
bool animationFramesSkipHighQualityRescale()
{
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    window.show();
    QCoreApplication::processEvents();
    // tests/fixtures/animated.gif: 1x1, two frames of 100 ms, looping.
    const QByteArray gif = QByteArray::fromHex(
        "47494638396101000100800000ff00000000ff21ff0b4e45545343415045322e30030100000021f9"
        "04000a0000002c000000000100010000020244010021f904000a0000002c00000000010001000002"
        "024c01003b");
    QImage first(1, 1, QImage::Format_ARGB32);
    first.fill(Qt::red);
    canvas.setImage(std::move(first), 0, QStringLiteral("animated-source"));
    const bool started = canvas.startAnimation(gif, QByteArrayLiteral("gif"));
    // Fitting a 1x1 image zooms to 300x; 0.001 brings it to 0.3x, which is
    // the high-quality downscale path.
    canvas.zoomAt(QPointF(200, 150), 0.001);
    canvas.grab();
    const int beforePlayback = canvas.highQualityRescaleCount();
    QElapsedTimer playback;
    playback.start();
    while (playback.elapsed() < 500) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        canvas.grab();
    }
    bool ok = check(started && canvas.zoomScale() < 1.0,
                    "animated test image plays below 100% zoom");
    ok &= check(canvas.highQualityRescaleCount() == beforePlayback,
                "animation frames are drawn without a high-quality rescale per frame");
    return ok;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--hidpi"))) {
        return highDpiDownscaleTargetsDevicePixels() ? 0 : 1;
    }
    bool ok = true;
    ok &= interactiveZoomDefersHighQualityRescale();
    ok &= rapidNavigationDefersHighQualityRescale();
    ok &= shortAnimationFrameDelaysAreClamped();
    ok &= animationFramesSkipHighQualityRescale();
    ok &= mouseMappingRules();
    ok &= sideClicksWheelAndDragButtons();
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    canvas.setSystemMoveHandler([] { return false; });
    QImage image(80, 60, QImage::Format_ARGB32);
    image.fill(Qt::red);
    window.move(100, 100);
    window.show();
    QCoreApplication::processEvents();

    int nativeMoveRequests = 0;
    canvas.setMoveWindowByDraggingImage(true);
    canvas.setSystemMoveHandler([&nativeMoveRequests] {
        ++nativeMoveRequests;
        return true;
    });
    const QPoint windowStartBeforeNativeMove = window.pos();
    drag(canvas, QPointF(200, 150), QPointF(32, 19));
    ok &= check(nativeMoveRequests == 1 && window.pos() == windowStartBeforeNativeMove,
                "successful system move requests leave positioning to the window manager");
    canvas.setSystemMoveHandler([] { return false; });

    canvas.setMoveWindowByDraggingImage(true);
    const QPoint windowStartWithoutImage = window.pos();
    drag(canvas, QPointF(200, 150), QPointF(32, 19));
    ok &= check(!canvas.hasImage() &&
                    window.pos() == windowStartWithoutImage + QPoint(32, 19),
                "enabled left-drag moves the containing window when no image is open");

    canvas.setImage(image);
    canvas.showActualSize();

    std::vector<ketupaview::ViewerCommand> mouseCommands;
    canvas.setCommandDispatcher(
        [&mouseCommands](ketupaview::ViewerCommand command, std::optional<QPointF>) {
            mouseCommands.push_back(command);
        });
    const QPointF mousePosition(200, 150);
    const QPointF globalMousePosition(canvas.mapToGlobal(mousePosition.toPoint()));
    QMouseEvent backPress(QEvent::MouseButtonPress, mousePosition, globalMousePosition,
                          Qt::BackButton, Qt::BackButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &backPress);
    QMouseEvent backDoubleClick(QEvent::MouseButtonDblClick, mousePosition,
                                globalMousePosition, Qt::BackButton, Qt::BackButton,
                                Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &backDoubleClick);

    QMouseEvent forwardPress(QEvent::MouseButtonPress, mousePosition,
                             globalMousePosition, Qt::ForwardButton, Qt::ForwardButton,
                             Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &forwardPress);
    QMouseEvent forwardDoubleClick(QEvent::MouseButtonDblClick, mousePosition,
                                   globalMousePosition, Qt::ForwardButton,
                                   Qt::ForwardButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &forwardDoubleClick);
    ok &= check(mouseCommands ==
                    std::vector<ketupaview::ViewerCommand>{
                        ketupaview::ViewerCommand::PreviousCollection,
                        ketupaview::ViewerCommand::PreviousCollection,
                        ketupaview::ViewerCommand::NextCollection,
                        ketupaview::ViewerCommand::NextCollection},
                "rapid back/forward presses each navigate without triggering the normal double-click action");

    QMouseEvent leftDoubleClick(QEvent::MouseButtonDblClick, mousePosition,
                                globalMousePosition, Qt::LeftButton, Qt::LeftButton,
                                Qt::NoModifier);
    QCoreApplication::sendEvent(&canvas, &leftDoubleClick);
    ok &= check(mouseCommands ==
                    std::vector<ketupaview::ViewerCommand>{
                        ketupaview::ViewerCommand::PreviousCollection,
                        ketupaview::ViewerCommand::PreviousCollection,
                        ketupaview::ViewerCommand::NextCollection,
                        ketupaview::ViewerCommand::NextCollection,
                        ketupaview::ViewerCommand::ToggleFullscreen},
                "ordinary left-button double-click action remains enabled");

    const QPoint windowStart = window.pos();
    const double zoomBeforeMove = canvas.zoomScale();
    drag(canvas, QPointF(200, 150), QPointF(32, 19));
    ok &= check(window.pos() == windowStart + QPoint(32, 19),
                "enabled left-drag moves the containing window");
    ok &= check(canvas.zoomScale() == zoomBeforeMove,
                "window dragging does not change the image zoom");

    const auto checkPanningAfterZoom = [&canvas, &window, &image](const auto &zoom) {
        canvas.setImage(image);
        canvas.showActualSize();
        zoom();
        const QPoint windowBeforePan = window.pos();
        const QImage imageBeforePan = canvas.grab().toImage();
        drag(canvas, QPointF(200, 150), QPointF(32, 19));
        return window.pos() == windowBeforePan && canvas.grab().toImage() != imageBeforePan;
    };
    ok &= check(checkPanningAfterZoom([&canvas] { canvas.zoomIn(); }),
                "zoom-in switches left-drag from moving the window to panning the image");
    ok &= check(checkPanningAfterZoom([&canvas] { canvas.zoomOut(); }),
                "zoom-out switches left-drag from moving the window to panning the image");
    ok &= check(checkPanningAfterZoom([&canvas] {
                    canvas.zoomAt(QPointF(200, 150), 1.2);
                }),
                "pointer-based zoom switches left-drag to image panning");

    canvas.setImage(image);
    canvas.showActualSize();
    canvas.setEnableImagePanningAfterZoom(false);
    canvas.zoomIn();
    const QPoint windowBeforeZoomedDrag = window.pos();
    drag(canvas, QPointF(200, 150), QPointF(32, 19));
    ok &= check(window.pos() == windowBeforeZoomedDrag + QPoint(32, 19),
                "disabling panning-after-zoom keeps left-drag moving the window");
    canvas.setEnableImagePanningAfterZoom(true);

    canvas.setImage(image);
    canvas.showActualSize();
    canvas.zoomIn();
    canvas.fitToWindow();
    const QPoint windowBeforeResetZoomDrag = window.pos();
    drag(canvas, QPointF(200, 150), QPointF(32, 19));
    ok &= check(window.pos() == windowBeforeResetZoomDrag + QPoint(32, 19),
                "fit-to-window clears the zoomed-image drag state");

    QImage overlayFixture(400, 300, QImage::Format_ARGB32);
    overlayFixture.fill(Qt::blue);
    canvas.setImage(overlayFixture);
    canvas.showActualSize();
    const QImage withoutOverlay = canvas.grab().toImage();
    const QString longFilename = QStringLiteral(
        "AReallyLongFilenameThatShouldWrapAcrossMultipleLinesInsteadOfRunningOffTheWindow.png");
    canvas.setImageInformationOverlay(
        longFilename + QStringLiteral("\n25.8MB\n2024/01/02 03:04:05\n1920×1080 (PNG)"),
        true, ketupaview::ImageInformationPosition::TopLeft, 70);
    const QImage overlayAtLeft = canvas.grab().toImage();
    const QPoint leftProbe(18, 18);
    const QPoint rightProbe(canvas.width() - 18, 18);
    ok &= check(overlayAtLeft.pixelColor(leftProbe) != withoutOverlay.pixelColor(leftProbe),
                "image information overlay is painted at the top left");
    canvas.setImageInformationOverlay(
        longFilename + QStringLiteral("\n25.8MB\n2024/01/02 03:04:05\n1920×1080 (PNG)"),
        true, ketupaview::ImageInformationPosition::TopLeft, 70, 56);
    const QImage overlayBelowChrome = canvas.grab().toImage();
    ok &= check(overlayBelowChrome.pixelColor(leftProbe) ==
                    withoutOverlay.pixelColor(leftProbe) &&
                    overlayBelowChrome.pixelColor(QPoint(24, 78)) !=
                        withoutOverlay.pixelColor(QPoint(24, 78)),
                "top-positioned image information clears the auto-hidden chrome area");
    canvas.setImageInformationOverlay(
        longFilename + QStringLiteral("\n25.8MB\n2024/01/02 03:04:05\n1920×1080 (PNG)"),
        true, ketupaview::ImageInformationPosition::TopLeft, 100);
    const QColor fullyOpaqueProbe = canvas.grab().toImage().pixelColor(leftProbe);
    ok &= check(overlayAtLeft.pixelColor(leftProbe).blue() > fullyOpaqueProbe.blue(),
                "image information background opacity follows its percentage setting");
    canvas.setImageInformationOverlay(
        longFilename + QStringLiteral("\n25.8MB\n2024/01/02 03:04:05\n1920×1080 (PNG)"),
        true, ketupaview::ImageInformationPosition::TopRight, 70);
    const QImage overlayAtRight = canvas.grab().toImage();
    ok &= check(overlayAtRight.pixelColor(rightProbe) != withoutOverlay.pixelColor(rightProbe) &&
                    overlayAtRight.pixelColor(leftProbe) == withoutOverlay.pixelColor(leftProbe),
                "image information overlay moves to and aligns at the top right");
    canvas.setAppearanceMode(ketupaview::AppearanceMode::Light);
    const QImage lightModeOverlay = canvas.grab().toImage();
    ok &= check(lightModeOverlay.pixelColor(rightProbe).red() >
                    overlayAtRight.pixelColor(rightProbe).red(),
                "image information overlay follows the selected light theme");
    canvas.setAppearanceMode(ketupaview::AppearanceMode::Dark);
    canvas.setImageInformationOverlay({}, false,
                                      ketupaview::ImageInformationPosition::TopLeft, 70);
    canvas.setWarningOverlayMessage(
        QStringLiteral("Could not open image.\nArchive image exceeds the configured size limit."));
    const QImage darkWarningOverlay = canvas.grab().toImage();
    canvas.setAppearanceMode(ketupaview::AppearanceMode::Light);
    const QImage lightWarningOverlay = canvas.grab().toImage();
    ok &= check(canvas.warningOverlayMessage().contains(QStringLiteral("configured size limit")) &&
                    darkWarningOverlay != withoutOverlay &&
                    lightWarningOverlay != darkWarningOverlay,
                "centered warning overlay renders and adapts to dark and light appearance");
    canvas.setWarningOverlayMessage({});
    canvas.setPlaceholderMessage(QStringLiteral("Loading…"));
    canvas.setImage({});
    ok &= check(canvas.grab().toImage() != darkWarningOverlay,
                "empty canvas shows a loading placeholder instead of a stale image");
    canvas.setPlaceholderMessage(QStringLiteral("Open an image to begin"));
    canvas.setImage(overlayFixture);
    canvas.setAppearanceMode(ketupaview::AppearanceMode::Dark);

    window.move(170, 130);
    canvas.setMoveWindowByDraggingImage(false);
    canvas.setImage(image);
    canvas.showActualSize();
    QCoreApplication::processEvents();
    const QPoint windowStartWithoutOption = window.pos();
    const QImage beforePan = canvas.grab().toImage();
    drag(canvas, QPointF(200, 150), QPointF(32, 19));
    const QImage afterPan = canvas.grab().toImage();
    ok &= check(window.pos() == windowStartWithoutOption,
                "disabled option leaves the window in place");
    ok &= check(beforePan != afterPan,
                "disabled option keeps the default image-panning behavior");

    std::vector<ketupaview::ui::NavigationPerfEvent> scaleEvents;
    ketupaview::ui::NavigationPerformance::setObserver(
        [&scaleEvents](const auto &event) { scaleEvents.push_back(event); });
    const QSize renderSize(400, 300);
    QImage rendered(renderSize, QImage::Format_ARGB32_Premultiplied);
    const auto renderFrame = [&canvas, &rendered](const QString &identity, quint64 operationId) {
        QImage source(800, 600, QImage::Format_ARGB32);
        source.fill(QColor(40, 90, 140));
        canvas.setImage(std::move(source), operationId, identity);
        canvas.render(&rendered);
        // Frames set in quick succession defer their exact rescale until
        // navigation settles; let it run so each frame's cache use counts.
        QElapsedTimer settle;
        settle.start();
        while (settle.elapsed() < 250) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
    };
    renderFrame(QStringLiteral("scaled-source-A-revision-1"), 101);
    renderFrame(QStringLiteral("scaled-source-B-revision-1"), 102);
    renderFrame(QStringLiteral("scaled-source-A-revision-1"), 103);
    renderFrame(QStringLiteral("scaled-source-A-revision-2"), 104);
    ketupaview::ui::NavigationPerformance::clearObserver();
    const auto scaledHits = std::count_if(
        scaleEvents.cbegin(), scaleEvents.cend(), [](const auto &event) {
            return event.stage == ketupaview::ui::NavigationPerfStage::ScaledImageCacheHit;
        });
    const auto scaledMisses = std::count_if(
        scaleEvents.cbegin(), scaleEvents.cend(), [](const auto &event) {
            return event.stage == ketupaview::ui::NavigationPerfStage::ScaledImageCacheMiss;
        });
    ok &= check(scaledHits == 1 && scaledMisses == 3 &&
                    canvas.scaledImageCacheCostKiB() <= 64 * 1024,
                "scaled frames reuse only the same source revision and remain within the cache budget");
    canvas.setScaledImageCacheMaximumCostKiB(0);
    renderFrame(QStringLiteral("scaled-cache-disabled"), 105);
    ok &= check(canvas.scaledImageCacheCostKiB() == 0,
                "setting the scaled-image cache budget to zero disables retained scaled images");
    return ok ? 0 : 1;
}
