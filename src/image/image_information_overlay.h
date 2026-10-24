#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QFont>
#include <QPainter>
#include <QString>

namespace ketupaview::ui::detail {

void paintImageInformationOverlay(QPainter &painter, const QRect &canvasRect,
                                  const QFont &baseFont, const QString &text,
                                  ImageInformationPosition position,
                                  int backgroundOpacityPercent, int topInset,
                                  AppearanceMode appearanceMode);

} // namespace ketupaview::ui::detail
