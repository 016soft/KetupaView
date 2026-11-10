#include "media_control_style.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <QToolButton>
#include <QTransform>
#include <QWidget>

#include <algorithm>

namespace ketupaview::ui::media_controls {
namespace {

int effectiveRadius(int radius, int size)
{
    return radius == RoundRadius ? size / 2 : std::min(radius, size / 2);
}

} // namespace

QString styleSheetColor(const QColor &color)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QString panelStyleSheet(const MediaControlTheme &theme)
{
    // A round radius follows the image-only height, so the video row keeps
    // the same corners.
    return QStringLiteral("QWidget#mediaControlPanel { background-color: %1; "
                          "border: %2px solid %3; border-radius: %4px; }"
                          "QLabel#mediaImageCounter { color: %5; font-weight: 600; "
                          "background: transparent; border: 0; padding: 0 3px; }")
        .arg(styleSheetColor(theme.background))
        .arg(theme.borderWidth)
        .arg(styleSheetColor(theme.borderColor))
        .arg(effectiveRadius(theme.cornerRadius, theme.height))
        .arg(styleSheetColor(theme.textColor));
}

QString sliderStyleSheet(const MediaControlTheme &theme)
{
    const int groove = theme.grooveHeight;
    const int handle = theme.handleSize;
    // The handle's 1px border adds to its size; the negative margin centres
    // it on the groove.
    const int handleMargin = -std::max(0, (handle + 2 - groove) / 2);
    return QStringLiteral(
               "QSlider::groove:horizontal { height: %1px; background: %2; border-radius: %3px; }"
               "QSlider::sub-page:horizontal { background: %4; border-radius: %3px; }"
               "QSlider::handle:horizontal { width: %5px; height: %5px; margin: %6px 0; "
               "background: %7; border: 1px solid %8; border-radius: %9px; }")
        .arg(groove)
        .arg(styleSheetColor(theme.grooveColor))
        .arg(groove / 2)
        .arg(styleSheetColor(theme.fillColor))
        .arg(handle)
        .arg(handleMargin)
        .arg(styleSheetColor(theme.handleColor))
        .arg(styleSheetColor(theme.handleBorderColor))
        .arg(handle / 2);
}

QString labelStyleSheet(const MediaControlTheme &theme)
{
    return QStringLiteral("QLabel { color: %1; background: transparent; border: 0; }")
        .arg(styleSheetColor(theme.textColor));
}

QIcon makeControlIcon(ControlGlyph glyph, const QColor &color)
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);

    switch (glyph) {
    case ControlGlyph::OpenImage: {
        painter.drawRoundedRect(QRectF(7, 5, 18, 22), 2, 2);
        painter.drawLine(QPointF(10, 22), QPointF(15, 16));
        painter.drawLine(QPointF(15, 16), QPointF(18, 19));
        painter.drawLine(QPointF(18, 19), QPointF(21, 15));
        painter.drawEllipse(QPointF(12, 11), 1.5, 1.5);
        break;
    }
    case ControlGlyph::OpenFolder: {
        QPainterPath folder;
        folder.moveTo(4, 10);
        folder.lineTo(13, 10);
        folder.lineTo(16, 13);
        folder.lineTo(28, 13);
        folder.lineTo(26, 25);
        folder.lineTo(5, 25);
        folder.closeSubpath();
        painter.drawPath(folder);
        painter.drawLine(QPointF(5, 14), QPointF(27, 14));
        break;
    }
    case ControlGlyph::ZoomIn:
    case ControlGlyph::ZoomOut: {
        painter.drawEllipse(QRectF(5, 5, 16, 16));
        painter.drawLine(QPointF(19, 19), QPointF(27, 27));
        painter.drawLine(QPointF(9, 13), QPointF(17, 13));
        if (glyph == ControlGlyph::ZoomIn) {
            painter.drawLine(QPointF(13, 9), QPointF(13, 17));
        }
        break;
    }
    case ControlGlyph::Previous:
    case ControlGlyph::Next: {
        const bool next = glyph == ControlGlyph::Next;
        const qreal edge = next ? 25 : 7;
        const qreal tip = next ? 8 : 25;
        painter.drawLine(QPointF(edge, 7), QPointF(edge, 25));
        painter.drawPolygon(QPolygonF{QPointF(tip, 7), QPointF(tip, 25),
                                      QPointF(next ? 23 : 9, 16)});
        break;
    }
    case ControlGlyph::Locked:
    case ControlGlyph::Unlocked: {
        const bool locked = glyph == ControlGlyph::Locked;
        painter.drawRoundedRect(QRectF(7, 14, 18, 14), 2, 2);
        QPainterPath shackle;
        if (locked) {
            shackle.moveTo(11, 14);
            shackle.lineTo(11, 11);
            shackle.cubicTo(11, 4, 21, 4, 21, 11);
            shackle.lineTo(21, 14);
        } else {
            shackle.moveTo(11, 14);
            shackle.lineTo(11, 11);
            shackle.cubicTo(11, 4, 21, 4, 21, 11);
        }
        painter.drawPath(shackle);
        painter.drawEllipse(QPointF(16, 20), 1, 1);
        painter.drawLine(QPointF(16, 21), QPointF(16, 24));
        break;
    }
    }
    return QIcon(pixmap);
}

QToolButton *makeButton(QWidget *parent, const QString &name, const QString &description)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setAccessibleName(description);
    button->setToolTip(description);
    button->setAutoRaise(true);
    return button;
}

void applyButtonTheme(QToolButton *button, const MediaControlTheme &theme,
                      const ButtonMetrics &metrics)
{
    button->setFixedSize(metrics.diameter, metrics.diameter);
    button->setIconSize(QSize(metrics.iconDiameter, metrics.iconDiameter));
    button->setStyleSheet(
        QStringLiteral("QToolButton { background-color: %1; border: %2px solid %3; "
                       "border-radius: %4px; }"
                       "QToolButton:hover { background-color: %5; border-color: %6; }"
                       "QToolButton:pressed, QToolButton:checked { background-color: %7; }"
                       "QToolButton:disabled { background-color: transparent; "
                       "border-color: transparent; }")
            .arg(styleSheetColor(theme.buttonBackground))
            .arg(theme.buttonBorderWidth)
            .arg(styleSheetColor(theme.buttonBorderColor))
            .arg(effectiveRadius(theme.buttonRadius, metrics.diameter))
            .arg(styleSheetColor(theme.buttonHoverBackground))
            .arg(styleSheetColor(theme.buttonHoverBorderColor))
            .arg(styleSheetColor(theme.buttonPressedBackground)));
}

QIcon rotationIcon(QWidget *styleWidget, bool rotateLeft, const QColor &color, int size)
{
    QPixmap pixmap =
        styleWidget->style()->standardIcon(QStyle::SP_BrowserReload).pixmap(QSize(size, size));
    if (pixmap.isNull()) {
        return {};
    }

    // Use Qt's familiar refresh glyph, mirrored for the opposite rotation,
    // with its mask tinted to match the other glyphs.
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();
    if (rotateLeft) {
        pixmap = pixmap.transformed(QTransform().scale(-1.0, 1.0));
    }
    return QIcon(pixmap);
}

QFrame *makeSeparator(QWidget *parent)
{
    auto *separator = new QFrame(parent);
    separator->setFrameShape(QFrame::VLine);
    return separator;
}

void applySeparatorTheme(QFrame *separator, const MediaControlTheme &theme)
{
    separator->setFixedHeight(theme.separatorHeight);
    separator->setStyleSheet(
        QStringLiteral("color: %1;").arg(styleSheetColor(theme.separatorColor)));
    separator->setVisible(theme.showSeparators);
}

QHBoxLayout *makeHorizontalButtonRow(QToolButton *leftButton, QToolButton *rightButton)
{
    auto *row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(leftButton);
    row->addWidget(rightButton);
    return row;
}

} // namespace ketupaview::ui::media_controls
