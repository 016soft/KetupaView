#pragma once

#include <QPoint>
#include <QSize>
#include <Qt>

namespace ketupaview::ui::detail {

inline constexpr int framelessResizeBorderWidth = 10;

inline Qt::Edges resizeEdgesAt(const QPoint &position, const QSize &size)
{
    Qt::Edges edges;
    if (position.x() < framelessResizeBorderWidth) {
        edges |= Qt::LeftEdge;
    } else if (position.x() >= size.width() - framelessResizeBorderWidth) {
        edges |= Qt::RightEdge;
    }
    if (position.y() < framelessResizeBorderWidth) {
        edges |= Qt::TopEdge;
    } else if (position.y() >= size.height() - framelessResizeBorderWidth) {
        edges |= Qt::BottomEdge;
    }
    return edges;
}

} // namespace ketupaview::ui::detail
