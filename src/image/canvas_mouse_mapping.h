#pragma once

#include <ketupaview/core/viewer_command.h>
#include <ketupaview/core/viewer_preferences.h>

#include <Qt>

#include <optional>

namespace ketupaview::ui {

// Pure mapping rules for ImageCanvas mouse input, kept free of widget state so
// they can be tested directly:
//  - which configurable MouseInput a left click is (side zones vs. center);
//  - which mouse button keeps a Pan drag alive for a given input;
//  - which ViewerCommand a configured MouseAction dispatches.

// Width share of each left/right screen-side click zone.
inline constexpr double SideClickZoneFraction = 0.12;

// Left/RightSideClick inside the outer zones, otherwise LeftButton.
[[nodiscard]] MouseInput leftClickInput(double x, double canvasWidth) noexcept;

// Button that ends a Pan drag started by this input; nullopt for inputs that
// cannot drag (wheel, double-click).
[[nodiscard]] std::optional<Qt::MouseButton> panDragButton(MouseInput input) noexcept;

// Command dispatched for an action; nullopt for None and Pan, which the
// canvas handles itself.
[[nodiscard]] std::optional<ViewerCommand> viewerCommandForMouseAction(
    MouseAction action) noexcept;

} // namespace ketupaview::ui
