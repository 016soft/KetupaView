#include "canvas_mouse_mapping.h"

namespace ketupaview::ui {

MouseInput leftClickInput(double x, double canvasWidth) noexcept
{
    const double sideWidth = canvasWidth * SideClickZoneFraction;
    if (x < sideWidth) {
        return MouseInput::LeftSideClick;
    }
    return x >= canvasWidth - sideWidth ? MouseInput::RightSideClick : MouseInput::LeftButton;
}

std::optional<Qt::MouseButton> panDragButton(MouseInput input) noexcept
{
    switch (input) {
    case MouseInput::LeftButton:
    case MouseInput::LeftSideClick:
    case MouseInput::RightSideClick: return Qt::LeftButton;
    case MouseInput::MiddleButton: return Qt::MiddleButton;
    case MouseInput::RightButton: return Qt::RightButton;
    case MouseInput::BackButton: return Qt::BackButton;
    case MouseInput::ForwardButton: return Qt::ForwardButton;
    case MouseInput::WheelUp:
    case MouseInput::WheelDown:
    case MouseInput::DoubleClick: return std::nullopt;
    }
    return std::nullopt;
}

std::optional<ViewerCommand> viewerCommandForMouseAction(MouseAction action) noexcept
{
    switch (action) {
    case MouseAction::OpenImage: return ViewerCommand::OpenImage;
    case MouseAction::OpenFolder: return ViewerCommand::OpenFolder;
    case MouseAction::PreviousPage: return ViewerCommand::PreviousPage;
    case MouseAction::NextPage: return ViewerCommand::NextPage;
    case MouseAction::PreviousCollection: return ViewerCommand::PreviousCollection;
    case MouseAction::NextCollection: return ViewerCommand::NextCollection;
    case MouseAction::ZoomIn: return ViewerCommand::ZoomIn;
    case MouseAction::ZoomOut: return ViewerCommand::ZoomOut;
    case MouseAction::FitToWindow: return ViewerCommand::FitToWindow;
    case MouseAction::FitToWidth: return ViewerCommand::FitToWidth;
    case MouseAction::ActualSize: return ViewerCommand::ActualSize;
    case MouseAction::ToggleFullscreen: return ViewerCommand::ToggleFullscreen;
    case MouseAction::RotateClockwise: return ViewerCommand::RotateClockwise;
    case MouseAction::RotateCounterClockwise: return ViewerCommand::RotateCounterClockwise;
    case MouseAction::FlipHorizontal: return ViewerCommand::FlipHorizontal;
    case MouseAction::FlipVertical: return ViewerCommand::FlipVertical;
    case MouseAction::None:
    case MouseAction::Pan: return std::nullopt;
    }
    return std::nullopt;
}

} // namespace ketupaview::ui
