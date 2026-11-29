#include "preferences_dialog_smoke_support.h"

#include "preferences/preferences_dialog.h"
#include "preferences/preferences_page_navigator.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>

bool verifyPreferencesDialogControls(const ketupaview::ViewerPreferences &preferences,
                                     QWidget *parent)
{
    PreferencesDialog dialog(preferences, parent);
    const auto *tabs = dialog.findChild<PreferencesPageNavigator *>();
    const auto *shortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("nextCollectionActionShortcutEditor"));
    const auto *showExifInformationShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("showExifInformationActionShortcutEditor"));
    const auto *deleteCurrentFileShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("deleteCurrentFileActionShortcutEditor"));
    const auto *openNewInstanceShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("openNewInstanceActionShortcutEditor"));
    const auto *closeCurrentSourceShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("closeCurrentSourceActionShortcutEditor"));
    const auto *slideshowStopShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("slideshowStopActionShortcutEditor"));
    const auto *slideshowRepeat =
        dialog.findChild<QCheckBox *>(QStringLiteral("slideshowRepeat"));
    const auto *slideshowRandom =
        dialog.findChild<QCheckBox *>(QStringLiteral("slideshowRandom"));
    const auto *slideshow15Seconds =
        dialog.findChild<QCheckBox *>(QStringLiteral("slideshowInterval_15"));
    const auto *backAction = dialog.findChild<QComboBox *>(QStringLiteral("mouseAction_3"));
    const auto *moveWindow =
        dialog.findChild<QCheckBox *>(QStringLiteral("moveWindowByDraggingImage"));
    const auto *keepMenuBarVisible = dialog.findChild<QCheckBox *>(
        QStringLiteral("keepMenuBarVisible"));
    const auto *menuBarHideDelay = dialog.findChild<QSpinBox *>(
        QStringLiteral("menuBarHideDelaySeconds"));
    const auto *hideTitleBarWithMenuBar =
        dialog.findChild<QCheckBox *>(QStringLiteral("hideTitleBarWithMenuBar"));
    const auto *hideStatusBarWithMenuBar =
        dialog.findChild<QCheckBox *>(QStringLiteral("hideStatusBarWithMenuBar"));
    const auto *showCompactImageCounter =
        dialog.findChild<QCheckBox *>(QStringLiteral("showCompactImageCounter"));
    const auto *compactCounterPosition =
        dialog.findChild<QComboBox *>(QStringLiteral("compactCounterPosition"));
    const auto *imageInformationPosition =
        dialog.findChild<QComboBox *>(QStringLiteral("imageInformationPosition"));
    const auto *rememberPosition =
        dialog.findChild<QCheckBox *>(QStringLiteral("rememberCollectionPosition"));
    const auto *windowBorder = dialog.findChild<QCheckBox *>(QStringLiteral("showWindowBorder"));
    const auto *imageScaling = dialog.findChild<QComboBox *>(QStringLiteral("imageScalingMode"));
    const auto *chromeOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("chromeOpacityPercent"));
    const auto *imageOverlayOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("imageOverlayOpacityPercent"));
    const auto *showNavigationControls =
        dialog.findChild<QCheckBox *>(QStringLiteral("showNavigationControls"));
    const auto *navigationHideDelay = dialog.findChild<QSpinBox *>(
        QStringLiteral("navigationControlHideDelaySeconds"));
    const auto *mediaControlOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("mediaControlOpacityPercent"));
    const auto *enableNotifications =
        dialog.findChild<QCheckBox *>(QStringLiteral("enableNotifications"));
    const auto *notificationOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("notificationOpacityPercent"));
    const auto *enableVideoPlayback =
        dialog.findChild<QCheckBox *>(QStringLiteral("enableVideoPlayback"));
    const auto *unloadVideoPlayer =
        dialog.findChild<QCheckBox *>(QStringLiteral("unloadVideoPlayer"));
    const auto *thumbnailCacheMode =
        dialog.findChild<QComboBox *>(QStringLiteral("thumbnailCacheMode"));
    const auto *thumbnailCacheLimit =
        dialog.findChild<QSpinBox *>(QStringLiteral("thumbnailCacheLimitMiB"));
    return tabs != nullptr && tabs->count() == 11 && shortcut != nullptr &&
           thumbnailCacheMode != nullptr && thumbnailCacheLimit != nullptr &&
           thumbnailCacheLimit->value() == preferences.thumbnailCacheLimitMiB &&
           enableVideoPlayback != nullptr && unloadVideoPlayer != nullptr &&
           enableVideoPlayback->isChecked() == preferences.enableVideoPlayback &&
           showExifInformationShortcut != nullptr && deleteCurrentFileShortcut != nullptr &&
           openNewInstanceShortcut != nullptr && closeCurrentSourceShortcut != nullptr &&
            deleteCurrentFileShortcut->keySequence() ==
                QKeySequence(preferences.keyboardShortcuts.value(
                                 QStringLiteral("deleteCurrentFileAction")),
                             QKeySequence::PortableText) &&
            openNewInstanceShortcut->keySequence().isEmpty() &&
            closeCurrentSourceShortcut->keySequence().isEmpty() &&
           backAction != nullptr &&
           slideshowStopShortcut != nullptr && slideshowRepeat != nullptr &&
           slideshowRandom != nullptr && slideshow15Seconds != nullptr &&
           slideshowStopShortcut->keySequence() == QKeySequence(QStringLiteral("Ctrl+0")) &&
           slideshowRepeat->isChecked() == preferences.slideshowRepeat &&
           slideshowRandom->isChecked() == preferences.slideshowRandom &&
           slideshow15Seconds->isChecked() ==
               preferences.slideshowAdditionalIntervalsSeconds.contains(15) &&
           moveWindow != nullptr && moveWindow->isChecked() && keepMenuBarVisible != nullptr &&
           menuBarHideDelay != nullptr &&
           menuBarHideDelay->value() == preferences.menuBarHideDelaySeconds &&
           menuBarHideDelay->isEnabled() == !preferences.alwaysShowMenuBar &&
           chromeOpacity != nullptr && chromeOpacity->value() == 100 &&
           imageOverlayOpacity != nullptr && imageOverlayOpacity->value() == 70 &&
           showNavigationControls != nullptr && showNavigationControls->isChecked() &&
           navigationHideDelay != nullptr && navigationHideDelay->value() == 3 &&
           mediaControlOpacity != nullptr && mediaControlOpacity->value() == 90 &&
           enableNotifications != nullptr && enableNotifications->isChecked() &&
           notificationOpacity != nullptr && notificationOpacity->value() == 90 &&
           rememberPosition != nullptr && !rememberPosition->isChecked() && windowBorder != nullptr &&
           !windowBorder->isChecked() && imageScaling != nullptr &&
           imageScaling->currentData().toInt() ==
               static_cast<int>(ketupaview::ImageScalingMode::HighQuality) &&
           keepMenuBarVisible->isChecked() && hideTitleBarWithMenuBar != nullptr &&
           hideTitleBarWithMenuBar->isChecked() && hideStatusBarWithMenuBar != nullptr &&
           hideStatusBarWithMenuBar->isChecked() && showCompactImageCounter != nullptr &&
           showCompactImageCounter->isChecked() && compactCounterPosition != nullptr &&
           compactCounterPosition->currentData().toInt() ==
               static_cast<int>(ketupaview::CompactCounterPosition::BottomLeft) &&
           imageInformationPosition != nullptr &&
           imageInformationPosition->currentData().toInt() ==
               static_cast<int>(ketupaview::ImageInformationPosition::TopRight) &&
           shortcut->keySequence().toString(QKeySequence::PortableText) ==
               QStringLiteral("Alt+Right") &&
           showExifInformationShortcut->keySequence().toString(QKeySequence::PortableText) ==
               QStringLiteral("Alt+I") &&
           backAction->currentData().toInt() ==
                static_cast<int>(ketupaview::MouseAction::NextPage);
}

bool verifyPreferencesDialogUsesApplicationTheme(
    const ketupaview::ViewerPreferences &preferences, QWidget *parent,
    const QPalette &expectedPalette)
{
    PreferencesDialog dialog(preferences, parent);
    const QString styleClass = QString::fromLatin1(qApp->style()->metaObject()->className());
    const auto *folderBoundary =
        dialog.findChild<QComboBox *>(QStringLiteral("folderPageBoundary"));
    if (!qApp->styleSheet().isEmpty() || !dialog.styleSheet().isEmpty() ||
        styleClass != QString::fromLatin1(dialog.style()->metaObject()->className()) ||
        dialog.palette().color(QPalette::Window) != expectedPalette.color(QPalette::Window) ||
        dialog.palette().color(QPalette::WindowText) !=
            expectedPalette.color(QPalette::WindowText) ||
        dialog.palette().color(QPalette::Base) != expectedPalette.color(QPalette::Base) ||
        dialog.palette().color(QPalette::ButtonText) !=
            expectedPalette.color(QPalette::ButtonText) ||
        dialog.palette().color(QPalette::Mid) != expectedPalette.color(QPalette::Mid) ||
        folderBoundary == nullptr ||
        folderBoundary->palette().color(QPalette::Text) !=
            expectedPalette.color(QPalette::Text)) {
        return false;
    }
    for (const QWidget *widget : dialog.findChildren<QWidget *>()) {
        const bool isStandardControl =
            qobject_cast<const QComboBox *>(widget) != nullptr ||
            qobject_cast<const QAbstractSpinBox *>(widget) != nullptr ||
            qobject_cast<const QCheckBox *>(widget) != nullptr ||
            qobject_cast<const QLineEdit *>(widget) != nullptr ||
            qobject_cast<const QPushButton *>(widget) != nullptr ||
            qobject_cast<const QKeySequenceEdit *>(widget) != nullptr ||
            qobject_cast<const QTableWidget *>(widget) != nullptr ||
            qobject_cast<const QDialogButtonBox *>(widget) != nullptr ||
            qobject_cast<const QTabBar *>(widget) != nullptr ||
            qobject_cast<const QTabWidget *>(widget) != nullptr ||
            qobject_cast<const QHeaderView *>(widget) != nullptr ||
            qobject_cast<const QAbstractItemView *>(widget) != nullptr;
        if (isStandardControl &&
            (!widget->styleSheet().isEmpty() ||
             QString::fromLatin1(widget->style()->metaObject()->className()) != styleClass)) {
            return false;
        }
    }
    return true;
}

bool chooseAppearanceThroughPreferencesDialog(
    QWidget *parent, const std::function<void()> &openPreferences,
    ketupaview::AppearanceMode expectedSelection, ketupaview::AppearanceMode newSelection,
    bool accept)
{
    bool dialogOpened = false;
    bool initialSelectionMatched = false;
    bool newSelectionAvailable = false;
    QTimer::singleShot(0, parent, [&, expectedSelection, newSelection, accept] {
        auto *dialog = dynamic_cast<PreferencesDialog *>(QApplication::activeModalWidget());
        if (dialog == nullptr) {
            if (QWidget *modal = QApplication::activeModalWidget()) {
                modal->close();
            }
            return;
        }
        dialogOpened = true;
        auto *appearance = dialog->findChild<QComboBox *>(QStringLiteral("appearanceMode"));
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (appearance == nullptr || buttons == nullptr) {
            dialog->reject();
            return;
        }
        initialSelectionMatched =
            appearance->currentData().toInt() == static_cast<int>(expectedSelection);
        const int newIndex = appearance->findData(static_cast<int>(newSelection));
        newSelectionAvailable = newIndex >= 0;
        if (newSelectionAvailable) {
            appearance->setCurrentIndex(newIndex);
        }
        const QDialogButtonBox::StandardButton button =
            accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel;
        if (QPushButton *clicked = buttons->button(button)) {
            clicked->click();
        } else {
            dialog->reject();
            newSelectionAvailable = false;
        }
    });
    openPreferences();
    return dialogOpened && initialSelectionMatched && newSelectionAvailable;
}
