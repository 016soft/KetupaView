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
    // Opens the thumbnail overview of the current folder or archive.
    ShowThumbnails,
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
