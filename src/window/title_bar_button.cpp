#include "title_bar_button.h"

#include "theme/application_theme.h"

#include <QEnterEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

namespace ketupaview::ui {
namespace {

QPainterPath glyphPath(TitleBarGlyph glyph)
{
    QPainterPath path;
    switch (glyph) {
    case TitleBarGlyph::Close:
        path.moveTo(6.75, 6.75);
        path.lineTo(17.25, 17.25);
        path.moveTo(17.25, 6.75);
        path.lineTo(6.75, 17.25);
        break;
    case TitleBarGlyph::Fullscreen:
        path.moveTo(8.5, 4.75);
        path.lineTo(4.75, 4.75);
        path.lineTo(4.75, 8.5);
        path.moveTo(15.5, 4.75);
        path.lineTo(19.25, 4.75);
        path.lineTo(19.25, 8.5);
        path.moveTo(19.25, 15.5);
        path.lineTo(19.25, 19.25);
        path.lineTo(15.5, 19.25);
        path.moveTo(8.5, 19.25);
        path.lineTo(4.75, 19.25);
        path.lineTo(4.75, 15.5);
        break;
    case TitleBarGlyph::Maximize:
        path.addRect(QRectF(5.75, 6.25, 12.5, 11.5));
        break;
    case TitleBarGlyph::Minimize:
        path.moveTo(5.5, 17.25);
        path.lineTo(18.5, 17.25);
        break;
    case TitleBarGlyph::Restore:
        path.moveTo(8.25, 5.5);
        path.lineTo(18.5, 5.5);
        path.lineTo(18.5, 15.75);
        path.moveTo(15.75, 8.25);
        path.lineTo(5.5, 8.25);
        path.lineTo(5.5, 18.5);
        path.lineTo(15.75, 18.5);
        path.closeSubpath();
        path.moveTo(15.75, 8.25);
        path.lineTo(15.75, 18.5);
        break;
    }
    return path;
}

} // namespace

TitleBarButton::TitleBarButton(TitleBarGlyph glyph, AppearanceMode appearanceMode,
                               QWidget *parent)
    : QToolButton(parent)
    , glyph_(glyph)
    , appearanceMode_(appearanceMode)
{
    setAutoRaise(false);
    setAttribute(Qt::WA_Hover, true);
}

void TitleBarButton::setGlyph(TitleBarGlyph glyph)
{
    if (glyph_ == glyph) {
        return;
    }
    glyph_ = glyph;
    update();
}

TitleBarGlyph TitleBarButton::glyph() const noexcept
{
    return glyph_;
}

void TitleBarButton::setAppearanceMode(AppearanceMode appearanceMode)
{
    if (appearanceMode_ == appearanceMode) {
        return;
    }
    appearanceMode_ = appearanceMode;
    update();
}

void TitleBarButton::paintEvent(QPaintEvent *)
{
    const ThemeColors colors = themeColors(appearanceMode_);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool highlighted = hovered_ || underMouse();
    QColor glyphColor = colors.text;
    if (!isEnabled()) {
        glyphColor.setAlphaF(glyphColor.alphaF() * 0.5);
    }

    if (glyph_ == TitleBarGlyph::Close && highlighted) {
        painter.fillRect(rect(), isDown() ? colors.closePressed : colors.closeHover);
        glyphColor = Qt::white;
    } else if (highlighted) {
        painter.fillRect(rect(), colors.hoverOverlay);
    } else if (hasFocus()) {
        QPen focusPen(palette().color(QPalette::Highlight));
        focusPen.setWidth(1);
        painter.setPen(focusPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(1, 1, -2, -2));
    }

    constexpr qreal glyphSize = 18.0;
    painter.save();
    painter.translate((width() - glyphSize) / 2.0, (height() - glyphSize) / 2.0);
    painter.scale(glyphSize / 24.0, glyphSize / 24.0);
    painter.setPen(QPen(glyphColor, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(glyphPath(glyph_));
    painter.restore();
}

void TitleBarButton::enterEvent(QEnterEvent *event)
{
    hovered_ = true;
    QToolButton::enterEvent(event);
    update();
}

void TitleBarButton::leaveEvent(QEvent *event)
{
    hovered_ = false;
    QToolButton::leaveEvent(event);
    update();
}

} // namespace ketupaview::ui
