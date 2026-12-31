// Wheel steps on the image canvas (CanvasMouseController::wheel): one notch
// is one step, however many events report it.
#include "image/image_canvas.h"

#include <QApplication>
#include <QImage>
#include <QWheelEvent>
#include <QWidget>

#include <iostream>
#include <optional>
#include <vector>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

// Sends one wheel event; returns whether the canvas consumed it.
bool sendWheel(ImageCanvas &canvas, int delta, quint64 timestamp)
{
    const QPointF position(200, 150);
    QWheelEvent event(position, canvas.mapToGlobal(position), QPoint(), QPoint(0, delta),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    event.setTimestamp(timestamp);
    QCoreApplication::sendEvent(&canvas, &event);
    return event.isAccepted();
}

bool wheelStepsOncePerNotch()
{
    using ketupaview::MouseAction;
    using ketupaview::MouseInput;
    using ketupaview::ViewerCommand;
    QWidget window;
    window.resize(400, 300);
    ImageCanvas canvas(&window);
    canvas.setGeometry(window.rect());
    std::vector<ViewerCommand> commands;
    canvas.setCommandDispatcher(
        [&commands](ViewerCommand command, std::optional<QPointF>) {
            commands.push_back(command);
        });
    auto actions = ketupaview::ViewerPreferences::defaults().mouseActions;
    actions[static_cast<int>(MouseInput::WheelUp)] = MouseAction::PreviousPage;
    actions[static_cast<int>(MouseInput::WheelDown)] = MouseAction::NextPage;
    canvas.setMouseActions(actions);
    using Commands = std::vector<ViewerCommand>;
    const auto next = [](std::size_t count) { return Commands(count, ViewerCommand::NextPage); };
    const auto previous = [](std::size_t count) {
        return Commands(count, ViewerCommand::PreviousPage);
    };
    // Far apart, so every case starts after a pause.
    quint64 now = 0;
    const auto startCase = [&] {
        now += 10'000;
        commands.clear();
    };

    startCase();
    bool ok = check(!sendWheel(canvas, -120, now) && commands.empty(),
                    "without an image the wheel is not consumed");
    QImage image(800, 600, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    canvas.setImage(image);

    startCase();
    ok &= check(sendWheel(canvas, -120, now) && commands == next(1),
                "a full notch steps once, at once");

    startCase();
    ok &= check(sendWheel(canvas, -60, now) && commands.empty(),
                "half a notch is consumed without a step");
    ok &= check(sendWheel(canvas, -60, now + 5) && commands == next(1),
                "two half notches step once");

    startCase();
    for (int part = 0; part < 8; ++part) {
        sendWheel(canvas, -15, now + part);
    }
    ok &= check(commands == next(1), "a notch in eight parts steps once");
    for (int part = 0; part < 16; ++part) {
        sendWheel(canvas, -15, now + 8 + part);
    }
    ok &= check(commands == next(3), "two more notches in parts step twice more");

    startCase();
    for (int notch = 0; notch < 10; ++notch) {
        sendWheel(canvas, -120, now + notch * 10);
    }
    ok &= check(commands == next(10), "ten quick notches step ten times");

    startCase();
    sendWheel(canvas, -360, now);
    ok &= check(commands == next(3), "three notches in one event step three times");

    startCase();
    sendWheel(canvas, -180, now);
    ok &= check(commands == next(1), "one and a half notches step once");
    sendWheel(canvas, -60, now + 5);
    ok &= check(commands == next(2), "the remaining half counts towards the next step");

    startCase();
    sendWheel(canvas, -90, now);
    sendWheel(canvas, 60, now + 5);
    ok &= check(commands.empty(), "reversing drops the unfinished notch");
    sendWheel(canvas, 60, now + 10);
    ok &= check(commands == previous(1), "a full notch after reversing steps back once");

    startCase();
    sendWheel(canvas, -120, now);
    sendWheel(canvas, 120, now + 5);
    ok &= check(commands == Commands{ViewerCommand::NextPage, ViewerCommand::PreviousPage},
                "a full notch back steps back at once");

    startCase();
    sendWheel(canvas, -60, now);
    sendWheel(canvas, -60, now + 400);
    ok &= check(commands == next(1), "a slow notch within the pause limit still steps");

    startCase();
    sendWheel(canvas, -60, now);
    sendWheel(canvas, -60, now + 401);
    ok &= check(commands.empty(), "a pause drops the unfinished notch");
    sendWheel(canvas, -60, now + 406);
    ok &= check(commands == next(1), "the notch after a pause steps once");

    startCase();
    sendWheel(canvas, -60, now);
    sendWheel(canvas, -60, 1);
    ok &= check(commands.empty(), "an event clock that restarted counts as a pause");

    startCase();
    sendWheel(canvas, -60, now);
    ok &= check(!sendWheel(canvas, 0, now + 5) && commands.empty(),
                "a horizontal-only event is not consumed");
    sendWheel(canvas, -60, now + 10);
    ok &= check(commands == next(1), "and does not disturb the unfinished notch");

    actions[static_cast<int>(MouseInput::WheelUp)] = MouseAction::ZoomIn;
    actions[static_cast<int>(MouseInput::WheelDown)] = MouseAction::None;
    canvas.setMouseActions(actions);
    startCase();
    ok &= check(!sendWheel(canvas, -120, now) && commands.empty(),
                "an unbound wheel direction is not consumed");
    sendWheel(canvas, 60, now + 5);
    sendWheel(canvas, 60, now + 10);
    ok &= check(commands == Commands{ViewerCommand::ZoomIn},
                "wheel zoom also steps once per notch");
    return ok;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    return wheelStepsOncePerNotch() ? 0 : 1;
}
