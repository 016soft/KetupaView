#include <ketupaview/core/viewer_preferences.h>

#include <QCoreApplication>

// Translated display names for the mouse bindings shown in Preferences.
// Keyboard command names live with the command table in keyboard_commands.cpp.
// Strings keep the "ViewerPreferences" context so existing translations apply.

namespace ketupaview {

QString mouseInputName(MouseInput input)
{
    switch (input) {
    case MouseInput::LeftButton:
        return QCoreApplication::translate("ViewerPreferences", "Left button");
    case MouseInput::MiddleButton:
        return QCoreApplication::translate("ViewerPreferences", "Middle button");
    case MouseInput::RightButton:
        return QCoreApplication::translate("ViewerPreferences", "Right button");
    case MouseInput::BackButton:
        return QCoreApplication::translate("ViewerPreferences", "Back / X button");
    case MouseInput::ForwardButton:
        return QCoreApplication::translate("ViewerPreferences", "Forward / Y button");
    case MouseInput::WheelUp:
        return QCoreApplication::translate("ViewerPreferences", "Wheel up");
    case MouseInput::WheelDown:
        return QCoreApplication::translate("ViewerPreferences", "Wheel down");
    case MouseInput::DoubleClick:
        return QCoreApplication::translate("ViewerPreferences", "Double-click");
    case MouseInput::LeftSideClick:
        return QCoreApplication::translate("ViewerPreferences", "Left screen-side click");
    case MouseInput::RightSideClick:
        return QCoreApplication::translate("ViewerPreferences", "Right screen-side click");
    }
    return QCoreApplication::translate("ViewerPreferences", "Unknown input");
}

QString mouseActionName(MouseAction action)
{
    switch (action) {
    case MouseAction::None:
        return QCoreApplication::translate("ViewerPreferences", "No action");
    case MouseAction::Pan:
        return QCoreApplication::translate("ViewerPreferences", "Pan image");
    case MouseAction::OpenImage:
        return QCoreApplication::translate("ViewerPreferences", "Open image");
    case MouseAction::OpenFolder:
        return QCoreApplication::translate("ViewerPreferences", "Open folder");
    case MouseAction::PreviousPage:
        return QCoreApplication::translate("ViewerPreferences", "Previous image/page");
    case MouseAction::NextPage:
        return QCoreApplication::translate("ViewerPreferences", "Next image/page");
    case MouseAction::PreviousCollection:
        return QCoreApplication::translate("ViewerPreferences", "Previous folder/archive");
    case MouseAction::NextCollection:
        return QCoreApplication::translate("ViewerPreferences", "Next folder/archive");
    case MouseAction::ZoomIn:
        return QCoreApplication::translate("ViewerPreferences", "Zoom in");
    case MouseAction::ZoomOut:
        return QCoreApplication::translate("ViewerPreferences", "Zoom out");
    case MouseAction::FitToWindow:
        return QCoreApplication::translate("ViewerPreferences", "Fit to window");
    case MouseAction::FitToWidth:
        return QCoreApplication::translate("ViewerPreferences", "Fit to width");
    case MouseAction::ActualSize:
        return QCoreApplication::translate("ViewerPreferences", "Actual size");
    case MouseAction::ToggleFullscreen:
        return QCoreApplication::translate("ViewerPreferences", "Toggle fullscreen");
    case MouseAction::RotateClockwise:
        return QCoreApplication::translate("ViewerPreferences", "Rotate clockwise");
    case MouseAction::RotateCounterClockwise:
        return QCoreApplication::translate("ViewerPreferences", "Rotate counter-clockwise");
    case MouseAction::FlipHorizontal:
        return QCoreApplication::translate("ViewerPreferences", "Flip horizontally");
    case MouseAction::FlipVertical:
        return QCoreApplication::translate("ViewerPreferences", "Flip vertically");
    }
    return QCoreApplication::translate("ViewerPreferences", "No action");
}

} // namespace ketupaview
