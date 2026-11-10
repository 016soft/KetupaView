#pragma once

#include "theme/viewer_theme.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QFont>
#include <QPainter>
#include <QString>

namespace ketupaview::ui::detail {

void paintImageInformationOverlay(QPainter &painter, const QRect &canvasRect,
                                  const QFont &baseFont, const QString &text,
                                  ImageInformationPosition position,
                                  int backgroundOpacityPercent, int topInset,
                                  AppearanceMode appearanceMode,
                                  const ui::themes::OverlayBoxTheme &theme);

} // namespace ketupaview::ui::detail
