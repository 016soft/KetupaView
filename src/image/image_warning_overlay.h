#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QFont>
#include <QPainter>
#include <QRect>
#include <QString>

namespace ketupaview::ui::detail {

// Paints the centered warning panel (triangle icon + wrapped message) that the
// canvas shows over the image, e.g. when an archive entry exceeds the size
// limit. Does nothing for an empty message or an empty canvas.
void paintImageWarningOverlay(QPainter &painter, const QRect &canvasRect,
                              const QFont &font, const QString &message,
                              AppearanceMode appearanceMode);

} // namespace ketupaview::ui::detail
