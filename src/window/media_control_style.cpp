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

namespace ketupaview::ui::media_controls {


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

QToolButton *makeButton(QWidget *parent, const QString &name, const QString &description,
                        MediaControlStyle::ButtonMetrics metrics)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setAccessibleName(description);
    button->setToolTip(description);
    button->setAutoRaise(true);
    button->setFixedSize(metrics.diameter, metrics.diameter);
    button->setIconSize(QSize(metrics.iconDiameter, metrics.iconDiameter));
    button->setStyleSheet(
        QString::fromLatin1(MediaControlStyle::ButtonStyleTemplate)
            .arg(QString::fromLatin1(MediaControlStyle::ButtonBackground))
            .arg(QString::fromLatin1(MediaControlStyle::ButtonBorder))
            .arg(metrics.diameter / 2)
            .arg(QString::fromLatin1(MediaControlStyle::ButtonHoverBackground))
            .arg(QString::fromLatin1(MediaControlStyle::ButtonHoverBorder))
            .arg(QString::fromLatin1(MediaControlStyle::ButtonPressedBackground)));
    return button;
}

QToolButton *makeGlyphButton(QWidget *parent, const QString &name,
                             const QString &description, ControlGlyph glyph,
                             MediaControlStyle::ButtonMetrics metrics)
{
    auto *button = makeButton(parent, name, description, metrics);
    button->setIcon(makeControlIcon(glyph, MediaControlStyle::IconColor));
    return button;
}

QIcon rotationIcon(QWidget *styleWidget, bool rotateLeft)
{
    QPixmap pixmap = styleWidget->style()
                         ->standardIcon(QStyle::SP_BrowserReload)
                         .pixmap(QSize(MediaControlStyle::RotationIconSize,
                                       MediaControlStyle::RotationIconSize));
    if (pixmap.isNull()) {
        return {};
    }

    // Use Qt's familiar refresh glyph, mirrored for the opposite rotation.
    // Tint its mask to match the other light-on-dark media controls.
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), MediaControlStyle::IconColor);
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
    separator->setFixedHeight(MediaControlStyle::SeparatorHeight);
    separator->setStyleSheet(QStringLiteral("color: rgba(255,255,255,65);"));
    return separator;
}

QHBoxLayout *makeHorizontalButtonRow(QToolButton *leftButton, QToolButton *rightButton)
{
    auto *row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(MediaControlStyle::SideButtonSpacing);
    row->addWidget(leftButton);
    row->addWidget(rightButton);
    return row;
}

} // namespace ketupaview::ui::media_controls
