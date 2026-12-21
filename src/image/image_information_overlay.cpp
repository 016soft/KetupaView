#include "image_information_overlay.h"

#include "theme/application_theme.h"

#include <QFontMetrics>
#include <QStringList>

#include <algorithm>

namespace ketupaview::ui::detail {
namespace {

constexpr int maxLineCharacters = 48;
constexpr int maxFieldCharacters = 180;

QStringList wrapInformationLine(QString text, const QFontMetrics &fontMetrics, int maxWidth)
{
    if (text.size() > maxFieldCharacters) {
        text = text.left(maxFieldCharacters - 1) + QChar(0x2026);
    }

    QStringList lines;
    while (!text.isEmpty()) {
        int length = 0;
        int lastSpace = -1;
        while (length < text.size() && length < maxLineCharacters &&
               fontMetrics.horizontalAdvance(text.left(length + 1)) <= maxWidth) {
            if (text.at(length).isSpace()) {
                lastSpace = length;
            }
            ++length;
        }
        if (length == 0) {
            length = 1;
        }
        int consumed = length;
        if (length < text.size() && lastSpace > 0) {
            consumed = lastSpace;
        }
        QString line = text.left(consumed).trimmed();
        if (line.isEmpty()) {
            line = text.left(length);
            consumed = length;
        }
        lines.append(line);
        text.remove(0, consumed);
        while (!text.isEmpty() && text.front().isSpace()) {
            text.remove(0, 1);
        }
    }
    return lines;
}

} // namespace

void paintImageInformationOverlay(QPainter &painter, const QRect &canvasRect,
                                  const QFont &baseFont, const QString &text,
                                  ImageInformationPosition position,
                                  int backgroundOpacityPercent, int topInset,
                                  AppearanceMode appearanceMode,
                                  const ui::themes::OverlayBoxTheme &theme)
{
    if (text.isEmpty()) {
        return;
    }
    const int margin = theme.margin;
    const int paddingX = theme.horizontalPadding;
    const int paddingY = theme.verticalPadding;
    QFont overlayFont = baseFont;
    if (overlayFont.pointSizeF() > 0.0) {
        overlayFont.setPointSizeF(std::max(8.0, overlayFont.pointSizeF()));
    }
    const QFontMetrics metrics(overlayFont);
    const int availableWidth = std::max(1, canvasRect.width() - 2 * (margin + paddingX));
    const int maximumTextWidth =
        std::min(availableWidth, std::min(520, std::max(120, canvasRect.width() * 48 / 100)));
    QStringList lines;
    const QStringList fields = text.split(QLatin1Char('\n'));
    for (const QString &field : fields) {
        lines.append(wrapInformationLine(field, metrics, maximumTextWidth));
    }
    if (lines.isEmpty()) {
        return;
    }

    int contentWidth = 0;
    for (const QString &line : lines) {
        contentWidth = std::max(contentWidth, metrics.horizontalAdvance(line));
    }
    const int lineHeight = metrics.height() + 2;
    const int boxWidth = contentWidth + 2 * paddingX;
    const int boxHeight = static_cast<int>(lines.size()) * lineHeight + 2 * paddingY;
    const bool alignLeft = position == ImageInformationPosition::TopLeft;
    const int x = alignLeft ? margin : canvasRect.width() - margin - boxWidth;
    const int top = margin + std::max(0, topInset);
    const QRect box(x, top, boxWidth, boxHeight);

    painter.save();
    painter.setFont(overlayFont);
    painter.setPen(Qt::NoPen);
    // Unset theme colors follow the Dark/Light appearance; the opacity
    // preference scales the background's own alpha.
    const ThemeColors colors = themeColors(appearanceMode);
    QColor background = theme.background.value_or(colors.surface);
    background.setAlpha(qRound(background.alpha() * std::clamp(backgroundOpacityPercent, 0, 100) /
                               100.0));
    painter.setBrush(background);
    painter.drawRoundedRect(box, theme.cornerRadius, theme.cornerRadius);
    QColor shadow = appearanceMode == AppearanceMode::Light ? QColor(Qt::white) : QColor(Qt::black);
    shadow.setAlpha(220);
    shadow = theme.shadowColor.value_or(shadow);
    const QColor textColor = theme.textColor.value_or(colors.text);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    for (int index = 0; index < lines.size(); ++index) {
        const QString &line = lines.at(index);
        const int lineWidth = metrics.horizontalAdvance(line);
        const int textX = alignLeft ? x + paddingX : x + boxWidth - paddingX - lineWidth;
        const int baseline = top + paddingY + metrics.ascent() + index * lineHeight;
        painter.setPen(shadow);
        painter.drawText(textX + 1, baseline + 1, line);
        painter.setPen(textColor);
        painter.drawText(textX, baseline, line);
    }
    painter.restore();
}

} // namespace ketupaview::ui::detail
