#include "notification_style.h"

#include <algorithm>

namespace ketupaview::ui::themes {

QColor withOpacity(QColor color, int opacityPercent)
{
    color.setAlpha((color.alpha() * std::clamp(opacityPercent, 0, 100) + 50) / 100);
    return color;
}

QString styleSheetRgba(const QColor &color)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QString notificationPanelStyleSheet(const QString &objectName, const NotificationTheme &theme,
                                    int opacityPercent)
{
    return QStringLiteral("QWidget#%1 { background-color: %2; border: %3px solid %4; "
                          "border-radius: %5px; }")
        .arg(objectName, styleSheetRgba(withOpacity(theme.background, opacityPercent)))
        .arg(theme.borderWidth)
        .arg(styleSheetRgba(theme.borderColor))
        .arg(theme.cornerRadius);
}

QPoint notificationPosition(const NotificationTheme &theme, QSize canvasSize, QSize size, int top)
{
    const int inset = theme.edgeInset;
    int x = canvasSize.width() - size.width() - inset + 1;
    switch (theme.position) {
    case NotificationPosition::TopLeft: x = inset; break;
    case NotificationPosition::TopCenter: x = (canvasSize.width() - size.width()) / 2; break;
    case NotificationPosition::TopRight: break;
    }
    return {std::max(inset, x), top};
}

} // namespace ketupaview::ui::themes
