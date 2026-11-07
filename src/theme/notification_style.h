#pragma once

#include "viewer_theme.h"

#include <QColor>
#include <QPoint>
#include <QSize>
#include <QString>

// Shared styling for the notification-like panels over the canvas: the toast
// and the loading indicator.

namespace ketupaview::ui::themes {

// `color` with its alpha scaled by an opacity preference (0-100).
[[nodiscard]] QColor withOpacity(QColor color, int opacityPercent);
[[nodiscard]] QString styleSheetRgba(const QColor &color);
// Background and border rule for the panel's object name.
[[nodiscard]] QString notificationPanelStyleSheet(const QString &objectName,
                                                  const NotificationTheme &theme,
                                                  int opacityPercent);
// Top-left corner of a notification of `size` in a canvas of `canvasSize`,
// `top` pixels from the canvas top.
[[nodiscard]] QPoint notificationPosition(const NotificationTheme &theme, QSize canvasSize,
                                          QSize size, int top);

} // namespace ketupaview::ui::themes
