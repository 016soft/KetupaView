#pragma once

#include <QString>

namespace ketupaview::ui {

// Whether the video player can render: mpv's OpenGL renderer needs desktop
// OpenGL 2.1+ or OpenGL ES 2.0+. Without it, adding the QOpenGLWidget to the
// main window does not just fail for the video: Qt switches the whole window
// to OpenGL composition, and when that fails too (no GPU driver and no Qt
// software OpenGL, e.g. a Windows VM without 3D acceleration) the window
// stops being drawn and looks frozen. Checking first keeps image viewing
// working and gives the user an explanation instead.
struct OpenGlAvailability final {
    bool usable = false;
    // English diagnostic for the log: renderer and version, or the failure.
    QString details;
};

// Probes once per process with a hidden context and surface of the default
// format (the one QOpenGLWidget uses) and logs the result. GUI thread only.
// KETUPAVIEW_TEST_DISABLE_OPENGL=1 simulates a system without OpenGL.
[[nodiscard]] const OpenGlAvailability &openGlAvailability();

} // namespace ketupaview::ui
