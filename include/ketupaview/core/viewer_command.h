#pragma once

namespace ketupaview {

enum class ViewerCommand {
    OpenImage,
    OpenFolder,
    OpenAsNewInstance,
    CloseCurrentSource,
    OpenPreferences,
    DeleteCurrentFile,
    PreviousPage,
    NextPage,
    PreviousCollection,
    NextCollection,
    FitToWindow,
    FitToWidth,
    ActualSize,
    ZoomIn,
    ZoomOut,
    RotateClockwise,
    RotateCounterClockwise,
    FlipHorizontal,
    FlipVertical,
    ToggleFullscreen,
    ExitFullscreen,
};

} // namespace ketupaview
