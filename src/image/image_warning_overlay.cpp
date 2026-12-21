#include "image_warning_overlay.h"

#include "theme/application_theme.h"

#include <QColor>
#include <QFontMetrics>
#include <QPen>
#include <QPolygonF>

#include <algorithm>

namespace ketupaview::ui::detail {
namespace {

// Fixed warning-sign colors; they read on both the Dark and Light panels.
const QColor WarningIconOutline(0xB8, 0x79, 0x00);
const QColor WarningIconFill(0xF5, 0xC4, 0x51);
const QColor WarningIconGlyph(0x29, 0x25, 0x1C);

} // namespace

void paintImageWarningOverlay(QPainter &painter, const QRect &canvasRect,
                              const QFont &font, const QString &message,
                              AppearanceMode appearanceMode)
{
    const int width = canvasRect.width();
    const int height = canvasRect.height();
    if (message.isEmpty() || width <= 0 || height <= 0) {
        return;
    }

    const ThemeColors colors = themeColors(appearanceMode);
    const int panelWidth = std::min(640, std::max(1, width - 32));
    const int padding = panelWidth < 260 ? 12 : 20;
    const int iconSize = std::min(32, std::max(20, panelWidth / 5));
    const int iconTextGap = 14;
    const int textWidth = std::max(1, panelWidth - 2 * padding - iconSize - iconTextGap);
    const QFontMetrics metrics(font);
    const QRect measuredText = metrics.boundingRect(
        QRect(0, 0, textWidth, std::max(1, height - 2 * padding)),
        Qt::TextWordWrap | Qt::AlignLeft, message);
    const int contentHeight = std::max(iconSize, measuredText.height());
    const int panelHeight = std::min(height - 16, contentHeight + 2 * padding);
    const QRect panelRect((width - panelWidth) / 2, (height - panelHeight) / 2,
                          panelWidth, panelHeight);

    QColor panelColor = colors.surface;
    panelColor.setAlpha(248);
    painter.save();
    painter.setPen(QPen(colors.border, 1));
    painter.setBrush(panelColor);
    painter.drawRoundedRect(panelRect, 10, 10);

    const int iconX = panelRect.left() + padding;
    const int iconY = panelRect.center().y() - iconSize / 2;
    const QPointF top(iconX + iconSize / 2.0, iconY + 1.0);
    const QPointF bottomLeft(iconX + 1.0, iconY + iconSize - 1.0);
    const QPointF bottomRight(iconX + iconSize - 1.0, iconY + iconSize - 1.0);
    QPolygonF warningTriangle;
    warningTriangle << top << bottomRight << bottomLeft;
    painter.setPen(QPen(WarningIconOutline, 1.2));
    painter.setBrush(WarningIconFill);
    painter.drawPolygon(warningTriangle);
    painter.setPen(QPen(WarningIconGlyph, 2.2, Qt::SolidLine,
                        Qt::RoundCap));
    painter.drawLine(QPointF(iconX + iconSize / 2.0, iconY + iconSize * 0.34),
                     QPointF(iconX + iconSize / 2.0, iconY + iconSize * 0.59));
    painter.setBrush(WarningIconGlyph);
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPointF(iconX + iconSize / 2.0, iconY + iconSize * 0.73), 1.5, 1.5);

    const QRect textRect(panelRect.left() + padding + iconSize + iconTextGap,
                         panelRect.top() + padding,
                         textWidth, std::max(1, panelRect.height() - 2 * padding));
    painter.setPen(colors.text);
    painter.drawText(textRect, Qt::AlignVCenter | Qt::TextWordWrap,
                     message);
    painter.restore();
}

} // namespace ketupaview::ui::detail
