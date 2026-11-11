#include "viewer_theme.h"

#include <QCoreApplication>

namespace ketupaview::ui::themes {
namespace {

ViewerTheme makeTheme(const char *id, const char *name)
{
    ViewerTheme theme;
    theme.id = QString::fromLatin1(id);
    theme.name = QCoreApplication::translate("ViewerTheme", name);
    return theme;
}

// The original look: a dark pill with black outlines and the dark toast.
// The struct defaults hold these values.
ViewerTheme plainBlack()
{
    return makeTheme("plain-black", QT_TRANSLATE_NOOP("ViewerTheme", "Plain black"));
}

// Smaller, flat and square-cornered, close to the bottom edge. The default.
ViewerTheme compact()
{
    ViewerTheme theme = makeTheme("compact", QT_TRANSLATE_NOOP("ViewerTheme", "Compact"));
    MediaControlTheme &controls = theme.controls;
    controls.verticalInset = 10;
    controls.maximumWidth = 600;
    controls.height = 67;
    // Seek bar row plus the transport buttons row below it.
    controls.videoRowHeight = 50;
    controls.background = QColor(18, 18, 18, 232);
    controls.borderWidth = 0;
    controls.cornerRadius = 6;
    controls.horizontalPadding = 10;
    controls.verticalPadding = 6;
    controls.itemSpacing = 6;
    controls.rowSpacing = 3;
    controls.showSeparators = false;
    controls.primaryButton = {34, 22};
    controls.utilityButton = {26, 16};
    controls.buttonSpacing = 2;
    controls.buttonRadius = 4;
    controls.buttonBorderWidth = 0;
    controls.buttonBackground = QColor(0, 0, 0, 0);
    controls.buttonHoverBackground = QColor(255, 255, 255, 34);
    controls.buttonPressedBackground = QColor(255, 255, 255, 56);
    controls.sliderHeight = 18;
    controls.grooveHeight = 4;
    controls.handleSize = 10;
    controls.fillColor = QColor(210, 212, 216);
    controls.handleBorderColor = QColor(210, 212, 216);

    NotificationTheme &notifications = theme.notifications;
    notifications.edgeInset = 12;
    notifications.background = QColor(18, 18, 18);
    notifications.borderWidth = 0;
    notifications.cornerRadius = 6;
    notifications.horizontalPadding = 12;
    notifications.verticalPadding = 8;

    theme.information.cornerRadius = 4;
    theme.counter.cornerRadius = 3;
    return theme;
}

ViewerTheme light()
{
    ViewerTheme theme = makeTheme("light", QT_TRANSLATE_NOOP("ViewerTheme", "Light"));
    MediaControlTheme &controls = theme.controls;
    controls.background = QColor(246, 247, 249, 242);
    controls.borderColor = QColor(196, 200, 207);
    controls.borderWidth = 1;
    controls.separatorColor = QColor(0, 0, 0, 45);
    controls.buttonBackground = QColor(0, 0, 0, 8);
    controls.buttonBorderColor = QColor(0, 0, 0, 30);
    controls.buttonHoverBackground = QColor(0, 0, 0, 22);
    controls.buttonHoverBorderColor = QColor(0, 0, 0, 60);
    controls.buttonPressedBackground = QColor(0, 0, 0, 40);
    controls.iconColor = QColor(36, 39, 44);
    controls.textColor = QColor(31, 35, 40);
    controls.grooveColor = QColor(199, 202, 208);
    controls.fillColor = QColor(91, 98, 112);
    controls.handleColor = QColor(255, 255, 255);
    controls.handleBorderColor = QColor(138, 144, 153);

    NotificationTheme &notifications = theme.notifications;
    notifications.background = QColor(246, 247, 249);
    notifications.borderColor = QColor(196, 200, 207);
    notifications.borderWidth = 1;
    notifications.textColor = QColor(31, 35, 40);
    notifications.detailTextColor = QColor(90, 96, 106);
    notifications.spinnerColor = QColor(91, 98, 112);
    return theme;
}

// Translucent white over the image, for a lighter touch on photos.
ViewerTheme glass()
{
    ViewerTheme theme = makeTheme("glass", QT_TRANSLATE_NOOP("ViewerTheme", "Glass"));
    MediaControlTheme &controls = theme.controls;
    controls.background = QColor(255, 255, 255, 46);
    controls.borderColor = QColor(255, 255, 255, 110);
    controls.borderWidth = 1;
    controls.separatorColor = QColor(255, 255, 255, 80);
    controls.buttonBackground = QColor(255, 255, 255, 22);
    controls.buttonBorderColor = QColor(255, 255, 255, 50);
    controls.buttonHoverBackground = QColor(255, 255, 255, 60);
    controls.buttonHoverBorderColor = QColor(255, 255, 255, 140);
    controls.buttonPressedBackground = QColor(255, 255, 255, 90);
    controls.iconColor = QColor(255, 255, 255);
    controls.textColor = QColor(255, 255, 255);
    controls.grooveColor = QColor(255, 255, 255, 70);
    controls.fillColor = QColor(255, 255, 255, 210);
    controls.handleColor = QColor(255, 255, 255);
    controls.handleBorderColor = QColor(255, 255, 255, 140);

    NotificationTheme &notifications = theme.notifications;
    notifications.background = QColor(40, 44, 52, 150);
    notifications.borderColor = QColor(255, 255, 255, 110);
    notifications.borderWidth = 1;
    notifications.textColor = QColor(255, 255, 255);
    notifications.detailTextColor = QColor(255, 255, 255, 200);
    notifications.spinnerColor = QColor(255, 255, 255);
    return theme;
}

ViewerTheme ocean()
{
    ViewerTheme theme = makeTheme("ocean", QT_TRANSLATE_NOOP("ViewerTheme", "Ocean"));
    MediaControlTheme &controls = theme.controls;
    controls.background = QColor(13, 29, 50, 242);
    controls.borderColor = QColor(43, 108, 176);
    controls.separatorColor = QColor(66, 153, 225, 90);
    controls.buttonBackground = QColor(66, 153, 225, 28);
    controls.buttonBorderColor = QColor(66, 153, 225, 60);
    controls.buttonHoverBackground = QColor(66, 153, 225, 75);
    controls.buttonHoverBorderColor = QColor(99, 179, 237);
    controls.buttonPressedBackground = QColor(66, 153, 225, 120);
    controls.iconColor = QColor(230, 240, 255);
    controls.textColor = QColor(230, 240, 255);
    controls.grooveColor = QColor(35, 64, 95);
    controls.fillColor = QColor(66, 153, 225);
    controls.handleColor = QColor(230, 240, 255);
    controls.handleBorderColor = QColor(66, 153, 225);

    NotificationTheme &notifications = theme.notifications;
    notifications.background = QColor(13, 29, 50);
    notifications.borderColor = QColor(43, 108, 176);
    notifications.textColor = QColor(230, 240, 255);
    notifications.detailTextColor = QColor(160, 190, 225);
    notifications.spinnerColor = QColor(66, 153, 225);

    for (OverlayBoxTheme *box : {&theme.information, &theme.counter}) {
        box->background = QColor(13, 29, 50);
        box->textColor = QColor(230, 240, 255);
    }
    theme.information.shadowColor = QColor(0, 0, 0, 220);
    return theme;
}

} // namespace

QList<ViewerTheme> builtInThemes()
{
    return {compact(), plainBlack(), light(), glass(), ocean()};
}

bool isBuiltInTheme(const QString &id)
{
    for (const ViewerTheme &theme : builtInThemes()) {
        if (theme.id == id) {
            return true;
        }
    }
    return false;
}

ViewerTheme ThemeCatalog::theme(const QString &id) const
{
    for (const ViewerTheme &candidate : themes) {
        if (candidate.id == id) {
            return candidate;
        }
    }
    for (const ViewerTheme &candidate : themes) {
        if (candidate.id == QLatin1String(DefaultThemeId)) {
            return candidate;
        }
    }
    return compact();
}

bool ThemeCatalog::contains(const QString &id) const
{
    for (const ViewerTheme &candidate : themes) {
        if (candidate.id == id) {
            return true;
        }
    }
    return false;
}

} // namespace ketupaview::ui::themes
