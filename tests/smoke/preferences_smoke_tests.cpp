#include "main_window_smoke_tests.h"
#include "navigation/source_session.h"
#include "media_controls/media_control_panel.h"
#include "image/image_canvas.h"
#include "image/image_source_catalog.h"
#include "navigation/image_navigation_controller.h"
#include "navigation/slideshow_controller.h"
#include "preferences/preferences_dialog.h"
#include "preferences_dialog_smoke_support.h"
#include "theme/application_theme.h"
#include "window/window_chrome_helpers.h"
#include "window/menu_bar_auto_hide.h"
#include "window/window_chrome.h"
#include <QAction>
#include <QAbstractSpinBox>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QCoreApplication>
#include <QDir>
#include <QDebug>
#include <QFile>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QHeaderView>
#include <QImage>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QLayout>
#include <QMenuBar>
#include <QMenu>
#include <QMouseEvent>
#include <QPalette>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QStyleHints>
#include <QTableWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <string>
#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
using ketupaview::ui::toUtf8Path;
using ketupaview::ui::detail::resizeEdgesAt;

namespace {

struct ApplicationAppearanceRestore final {
    QPalette palette;
    Qt::ColorScheme colorScheme;

    ~ApplicationAppearanceRestore()
    {
        QGuiApplication::styleHints()->setColorScheme(colorScheme);
        QApplication::setPalette(palette);
    }
};

} // namespace

bool MainWindowSmokeTests::preferencesSmokeTest()
{
    // The Windows release executable uses the GUI subsystem, so Qt's stderr
    // messages are not always visible in CTest output. Keep a failure report
    // in the CTest working directory as well as emitting it through Qt logging.
    const QString failureReportPath =
        QDir::current().filePath(QStringLiteral("ketupaview-preferences-smoke-failure.log"));
    QFile::remove(failureReportPath);
    const auto fail = [&failureReportPath](int step, const QString &details = QString()) {
        const QString report =
            QStringLiteral("ketupaview_preferences_smoke FAILED at step %1\n"
                           "Qt: %2  platform: %3  style: %4\n"
                           "Details: %5\n")
                .arg(step)
                .arg(QString::fromLatin1(qVersion()))
                .arg(QGuiApplication::platformName())
                .arg(QString::fromLatin1(qApp->style()->metaObject()->className()))
                .arg(details.isEmpty() ? QStringLiteral("(see step in preferences_smoke_tests.cpp)")
                                       : details);
        qCritical().noquote() << report;
        QFile log(failureReportPath);
        if (log.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            log.write(report.toUtf8());
        } else {
            qWarning() << "Cannot write Preferences smoke failure report:"
                       << failureReportPath << log.errorString();
        }
        return false;
    };
    const ApplicationAppearanceRestore restoreAppearance{
        qApp->palette(), QGuiApplication::styleHints()->colorScheme()};
    QTemporaryDir directory;
    if (!directory.isValid()) {
        return fail(1);
    }
    const QSize resizeTestSize(400, 300);
    if (!resizeEdgesAt(QPoint(0, 150), resizeTestSize).testFlag(Qt::LeftEdge) ||
        !resizeEdgesAt(QPoint(399, 150), resizeTestSize).testFlag(Qt::RightEdge) ||
        !resizeEdgesAt(QPoint(200, 0), resizeTestSize).testFlag(Qt::TopEdge) ||
        !resizeEdgesAt(QPoint(200, 299), resizeTestSize).testFlag(Qt::BottomEdge) ||
        !resizeEdgesAt(QPoint(0, 0), resizeTestSize).testFlag(Qt::TopEdge) ||
        !resizeEdgesAt(QPoint(0, 0), resizeTestSize).testFlag(Qt::LeftEdge)) {
        return fail(20);
    }
    const QString autoHideStartupPath = directory.filePath(QStringLiteral("auto-hide-startup.ini"));
    auto autoHideStartupPreferences = ketupaview::ViewerPreferences::defaults();
    autoHideStartupPreferences.alwaysShowMenuBar = false;
    {
        QSettings autoHideStartupSettings(autoHideStartupPath, QSettings::IniFormat);
        autoHideStartupPreferences.save(autoHideStartupSettings);
        autoHideStartupSettings.sync();
        if (autoHideStartupSettings.status() != QSettings::NoError) {
            return fail(12);
        }
    }
    MainWindow autoHideStartupWindow(nullptr, autoHideStartupPath);
    if (autoHideStartupWindow.windowChrome_->menuBar()->isHidden() ||
        autoHideStartupWindow.windowChrome_->titleBar()->isHidden() ||
        !autoHideStartupWindow.statusBar()->isHidden() ||
        autoHideStartupWindow.windowChrome_->overlayStatusBar()->isHidden()) {
        return fail(13);
    }
    autoHideStartupWindow.preferences_.showWindowBorder = true;
    autoHideStartupWindow.preferences_.showBorderWhenUnfocused = false;
    autoHideStartupWindow.windowChrome_->setPreferences(autoHideStartupWindow.preferences_);
    autoHideStartupWindow.windowChrome_->updateWindowBorder();
    const QString windowColor = autoHideStartupWindow.palette().color(QPalette::Window).name();
    if (autoHideStartupWindow.windowChrome_->centralContainer()->layout()->contentsMargins() !=
            QMargins(5, 5, 5, 5) ||
        !autoHideStartupWindow.windowChrome_->centralContainer()->styleSheet().contains(
            windowColor, Qt::CaseInsensitive)) {
        return fail(51);
    }
    QCoreApplication::processEvents();
    const QRect borderReservedCanvasGeometry = autoHideStartupWindow.canvas_->geometry();
    autoHideStartupWindow.preferences_.blendBorderIntoWindowWhenUnfocused = false;
    autoHideStartupWindow.windowChrome_->setPreferences(autoHideStartupWindow.preferences_);
    autoHideStartupWindow.windowChrome_->updateWindowBorder();
    QCoreApplication::processEvents();
    if (autoHideStartupWindow.windowChrome_->centralContainer()->layout()->contentsMargins() !=
            QMargins(5, 5, 5, 5) ||
        autoHideStartupWindow.canvas_->geometry() != borderReservedCanvasGeometry ||
        !autoHideStartupWindow.windowChrome_->centralContainer()->styleSheet().contains(
            QStringLiteral("transparent"), Qt::CaseInsensitive)) {
        return fail(52);
    }
    autoHideStartupWindow.preferences_.showBorderWhenUnfocused = true;
    autoHideStartupWindow.windowChrome_->setPreferences(autoHideStartupWindow.preferences_);
    autoHideStartupWindow.windowChrome_->updateWindowBorder();
    QCoreApplication::processEvents();
    if (autoHideStartupWindow.windowChrome_->centralContainer()->layout()->contentsMargins() !=
            QMargins(5, 5, 5, 5) ||
        autoHideStartupWindow.canvas_->geometry() != borderReservedCanvasGeometry ||
        !autoHideStartupWindow.windowChrome_->centralContainer()->styleSheet().contains(
            QStringLiteral("#00ffff"), Qt::CaseInsensitive)) {
        return fail(53);
    }
    autoHideStartupWindow.preferences_.showWindowBorder = false;
    autoHideStartupWindow.windowChrome_->setPreferences(autoHideStartupWindow.preferences_);
    autoHideStartupWindow.windowChrome_->updateWindowBorder();
    if (!autoHideStartupWindow.windowChrome_->centralContainer()->styleSheet().isEmpty() ||
        autoHideStartupWindow.windowChrome_->centralContainer()->layout()->contentsMargins() != QMargins()) {
        return fail(55);
    }

    const QString settingsPath = directory.filePath(QStringLiteral("preferences-smoke.ini"));
    auto expected = ketupaview::ViewerPreferences::defaults();
    expected.folderPageBoundary = ketupaview::NavigationBoundary::Wrap;
    expected.archivePageBoundary = ketupaview::NavigationBoundary::Stop;
    expected.moveWindowByDraggingImage = true;
    expected.hideTitleBarWithMenuBar = true;
    expected.hideStatusBarWithMenuBar = true;
    expected.showCompactImageCounter = true;
    expected.compactCounterPosition = ketupaview::CompactCounterPosition::BottomLeft;
    expected.showExifInformation = true;
    expected.slideshowRepeat = true;
    expected.slideshowRandom = true;
    expected.slideshowAdditionalIntervalsSeconds = {15, 90};
    expected.imageInformationPosition = ketupaview::ImageInformationPosition::TopRight;
    expected.keyboardShortcuts[QStringLiteral("nextCollectionAction")] =
        QStringLiteral("Alt+Right");
    expected.keyboardShortcuts[QStringLiteral("showExifInformationAction")] =
        QStringLiteral("Alt+I");
    expected.mouseActions[static_cast<int>(ketupaview::MouseInput::BackButton)] =
        ketupaview::MouseAction::NextPage;
    {
        QSettings settings(settingsPath, QSettings::IniFormat);
        expected.save(settings);
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            return fail(2);
        }
    }
    QSettings settings(settingsPath, QSettings::IniFormat);
    const auto restored = ketupaview::ViewerPreferences::load(settings);
    if (restored.folderPageBoundary != ketupaview::NavigationBoundary::Wrap ||
        restored.archivePageBoundary != ketupaview::NavigationBoundary::Stop ||
        !restored.moveWindowByDraggingImage ||
        !restored.hideTitleBarWithMenuBar ||
        !restored.showExifInformation ||
        !restored.slideshowRepeat || !restored.slideshowRandom ||
        restored.slideshowAdditionalIntervalsSeconds != QList<int>{15, 90} ||
        restored.imageInformationPosition != ketupaview::ImageInformationPosition::TopRight ||
        restored.keyboardShortcuts.value(QStringLiteral("nextCollectionAction")) !=
            QStringLiteral("Alt+Right") ||
        restored.keyboardShortcuts.value(QStringLiteral("showExifInformationAction")) !=
            QStringLiteral("Alt+I") ||
        ketupaview::mouseAction(restored, ketupaview::MouseInput::BackButton) !=
            ketupaview::MouseAction::NextPage) {
        return fail(3);
    }

    if (!verifyPreferencesDialogControls(restored, this)) {
        return fail(4);
    }

    // Exercise the preference through MainWindow's load/apply path, not just
    // by configuring ImageCanvas directly.
    MainWindow configuredWindow(nullptr, settingsPath);
    configuredWindow.resize(480, 360);
    QImage testImage(80, 60, QImage::Format_ARGB32);
    testImage.fill(Qt::red);
    const QString firstCounterImagePath = directory.filePath(QStringLiteral("first.png"));
    const QString secondCounterImagePath = directory.filePath(QStringLiteral("second.png"));
    if (!testImage.save(firstCounterImagePath)) {
        return fail(26);
    }
    configuredWindow.canvas_->setImage(std::move(testImage));
    configuredWindow.canvas_->showActualSize();
    configuredWindow.sourceSession_->currentPath_ = firstCounterImagePath;
    const std::string firstCounterImage = toUtf8Path(firstCounterImagePath);
    const std::string secondCounterImage = toUtf8Path(secondCounterImagePath);
    configuredWindow.navigationController_->sequence().setFiles({firstCounterImage, secondCounterImage},
                                        firstCounterImage);
    configuredWindow.updateStatus();
    configuredWindow.show();
    QCoreApplication::processEvents();
    const QWidget *titleBar = configuredWindow.windowChrome_->titleBar();
#if defined(Q_OS_WIN)
    const HWND nativeWindow = reinterpret_cast<HWND>(configuredWindow.winId());
    const LONG_PTR nativeStyle = GetWindowLongPtrW(nativeWindow, GWL_STYLE);
    if ((nativeStyle & WS_THICKFRAME) == 0 || (nativeStyle & WS_MAXIMIZEBOX) == 0) {
        return fail(75);
    }
#endif
    const QRect closeButtonGeometry = configuredWindow.windowChrome_->closeButton()->geometry();
    if (closeButtonGeometry.top() != 0 ||
        closeButtonGeometry.right() != titleBar->rect().right()) {
        return fail(61);
    }
    const auto iconHasGlyphColor = [](QToolButton *button, bool lightGlyph) {
        const QImage image = button->grab().toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = image.pixelColor(x, y);
                if (color.alpha() > 0 &&
                    (lightGlyph ? color.red() > 200 && color.green() > 200 && color.blue() > 200
                                : color.red() < 60 && color.green() < 60 && color.blue() < 60)) {
                    return true;
                }
            }
        }
        return false;
    };
    configuredWindow.preferences_.appearanceMode = ketupaview::AppearanceMode::Light;
    configuredWindow.applyPreferences();
    if (!qApp->styleSheet().isEmpty()) {
        return fail(66);
    }
#if defined(Q_OS_WIN)
    if (QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light) {
        return fail(69);
    }
    const auto menus = configuredWindow.windowChrome_->menuBar()->findChildren<QMenu *>();
    if (menus.isEmpty() ||
        std::any_of(menus.cbegin(), menus.cend(), [](const QMenu *menu) {
            return !menu->styleSheet().contains(QStringLiteral("QMenu {"));
        })) {
        return fail(68);
    }
    const auto lightPalette = ketupaview::ui::themeColors(ketupaview::AppearanceMode::Light)
                                  .applicationPalette();
    if (!verifyPreferencesDialogUsesApplicationTheme(configuredWindow.preferences_,
                                                     &configuredWindow, lightPalette)) {
        return fail(69);
    }
#endif
    if (!iconHasGlyphColor(configuredWindow.windowChrome_->closeButton(), false)) {
        return fail(62);
    }
    if (!configuredWindow.compactImageCounter_->styleSheet().contains(
            QStringLiteral("color: rgba(32, 33, 36, 255)"))) {
        return fail(64);
    }
    configuredWindow.preferences_.appearanceMode = ketupaview::AppearanceMode::Dark;
    configuredWindow.applyPreferences();
    if (!qApp->styleSheet().isEmpty()) {
        return fail(67);
    }
#if defined(Q_OS_WIN)
    if (QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Dark) {
        return fail(70);
    }
#endif
    if (!iconHasGlyphColor(configuredWindow.windowChrome_->closeButton(), true)) {
        return fail(63);
    }
    if (!configuredWindow.compactImageCounter_->styleSheet().contains(
            QStringLiteral("color: rgba(242, 243, 245, 255)"))) {
        return fail(65);
    }
    const WId initialWindowId = configuredWindow.winId();
    configuredWindow.preferences_.chromeOpacityPercent = 47;
    configuredWindow.applyPreferences();
    const QString translucentBackground = QStringLiteral("rgba(32, 32, 32, 120)");
    if (!configuredWindow.windowChrome_->titleBar()->styleSheet().contains(
            translucentBackground) ||
        !configuredWindow.windowChrome_->menuBar()->styleSheet().contains(
            translucentBackground) ||
        !configuredWindow.statusBar()->styleSheet().contains(translucentBackground) ||
        !configuredWindow.windowChrome_->overlayStatusBar()->styleSheet().contains(
            translucentBackground)) {
        return fail(58);
    }
    configuredWindow.preferences_.chromeOpacityPercent = 100;
    configuredWindow.preferences_.imageOverlayOpacityPercent = 43;
    configuredWindow.applyPreferences();
    if (!configuredWindow.compactImageCounter_->styleSheet().contains(
            QStringLiteral("rgba(32, 32, 32, 110)"))) {
        return fail(59);
    }
    configuredWindow.preferences_.imageOverlayOpacityPercent = 70;
    configuredWindow.applyPreferences();
    if (configuredWindow.windowChrome_->titleBar()->isHidden() || configuredWindow.windowChrome_->menuBar()->isHidden()) {
        return fail(5);
    }
    QAction *showExifInformationAction = configuredWindow.findChild<QAction *>(
        QStringLiteral("showExifInformationAction"));
    QAction *slideshowStopAction =
        configuredWindow.findChild<QAction *>(QStringLiteral("slideshowStopAction"));
    QAction *slideshowInterval1Action =
        configuredWindow.findChild<QAction *>(QStringLiteral("slideshowInterval1Action"));
    QAction *slideshowInterval15Action =
        configuredWindow.findChild<QAction *>(QStringLiteral("slideshowInterval15Action"));
    QAction *slideshowRepeatAction =
        configuredWindow.findChild<QAction *>(QStringLiteral("slideshowRepeatAction"));
    QAction *slideshowRandomAction =
        configuredWindow.findChild<QAction *>(QStringLiteral("slideshowRandomAction"));
    if (showExifInformationAction == nullptr || !showExifInformationAction->isCheckable() ||
        !showExifInformationAction->isChecked() ||
        showExifInformationAction->shortcut() != QKeySequence(QStringLiteral("Alt+I")) ||
        slideshowStopAction == nullptr || !slideshowStopAction->isCheckable() ||
        slideshowStopAction->shortcut() != QKeySequence(QStringLiteral("Ctrl+0")) ||
        slideshowInterval1Action == nullptr || !slideshowInterval1Action->isCheckable() ||
        slideshowInterval1Action->shortcut() != QKeySequence(QStringLiteral("Ctrl+1")) ||
        slideshowInterval15Action == nullptr || !slideshowInterval15Action->isVisible() ||
        slideshowRepeatAction == nullptr || !slideshowRepeatAction->isCheckable() ||
        !slideshowRepeatAction->isChecked() ||
        slideshowRandomAction == nullptr || !slideshowRandomAction->isCheckable() ||
        !slideshowRandomAction->isChecked()) {
        return fail(22);
    }
    slideshowRepeatAction->setChecked(false);
    settings.sync();
    if (ketupaview::ViewerPreferences::load(settings).slideshowRepeat) {
        return fail(71);
    }
    slideshowRepeatAction->setChecked(true);
    slideshowRandomAction->setChecked(false);
    settings.sync();
    const auto persistedSlideshowFlags = ketupaview::ViewerPreferences::load(settings);
    if (!persistedSlideshowFlags.slideshowRepeat || persistedSlideshowFlags.slideshowRandom) {
        return fail(72);
    }
    slideshowRandomAction->setChecked(true);
    const QImage overlayVisible = configuredWindow.canvas_->grab().toImage();
    showExifInformationAction->setChecked(false);
    settings.sync();
    if (ketupaview::ViewerPreferences::load(settings).showExifInformation) {
        return fail(23);
    }
    const QImage overlayHidden = configuredWindow.canvas_->grab().toImage();
    if (overlayVisible == overlayHidden) {
        return fail(24);
    }
    showExifInformationAction->setChecked(true);
    settings.sync();
    if (!ketupaview::ViewerPreferences::load(settings).showExifInformation) {
        return fail(25);
    }

    const auto actionTriggeredByKey = [this, &configuredWindow](
                                         const QString &actionName, int key,
                                         Qt::KeyboardModifiers modifiers,
                                         const QString &text) {
        QAction *action = configuredWindow.findChild<QAction *>(actionName);
        if (action == nullptr) {
            return false;
        }
        int triggerCount = 0;
        const QMetaObject::Connection connection = connect(
            action, &QAction::triggered, this, [&triggerCount] { ++triggerCount; });
        configuredWindow.canvas_->setFocus(Qt::OtherFocusReason);
        QCoreApplication::processEvents();
        QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
        QCoreApplication::sendEvent(configuredWindow.canvas_, &press);
        QKeyEvent release(QEvent::KeyRelease, key, modifiers, text);
        QCoreApplication::sendEvent(configuredWindow.canvas_, &release);
        QCoreApplication::processEvents();
        disconnect(connection);
        if (triggerCount != 1) {
            qWarning() << "shortcut dispatch failed:" << actionName
                       << "count=" << triggerCount;
        }
        return triggerCount == 1;
    };
    showExifInformationAction->setShortcut(QKeySequence(Qt::Key_I));
    if (!actionTriggeredByKey(QStringLiteral("showExifInformationAction"), Qt::Key_I,
                              Qt::NoModifier, QStringLiteral("i")) ||
        !actionTriggeredByKey(QStringLiteral("slideshowInterval1Action"), Qt::Key_1,
                              Qt::ControlModifier, QStringLiteral("1")) ||
        !actionTriggeredByKey(QStringLiteral("actualSizeAction"), Qt::Key_1,
                              Qt::NoModifier, QStringLiteral("1")) ||
        !actionTriggeredByKey(QStringLiteral("flipHorizontalAction"), Qt::Key_H,
                              Qt::NoModifier, QStringLiteral("h")) ||
        !actionTriggeredByKey(QStringLiteral("flipVerticalAction"), Qt::Key_V,
                              Qt::NoModifier, QStringLiteral("v")) ||
        !actionTriggeredByKey(QStringLiteral("rotateCounterClockwiseAction"), Qt::Key_R,
                              Qt::ShiftModifier, QStringLiteral("R"))) {
        return fail(27);
    }
    if (!configuredWindow.slideshowController_->isRunning() ||
        configuredWindow.slideshowController_->intervalSeconds() != 1 ||
        !slideshowInterval1Action->isChecked()) {
        return fail(73);
    }
    if (!actionTriggeredByKey(QStringLiteral("slideshowStopAction"), Qt::Key_0,
                              Qt::ControlModifier, QStringLiteral("0")) ||
        configuredWindow.slideshowController_->isRunning() ||
        !slideshowStopAction->isChecked()) {
        return fail(74);
    }
    showExifInformationAction->setShortcut(QKeySequence(QStringLiteral("Alt+I")));
    configuredWindow.preferences_.showWindowBorder = true;
    configuredWindow.preferences_.showBorderWhenUnfocused = true;
    configuredWindow.preferences_.windowBorderWidth = 5;
    configuredWindow.preferences_.windowBorderColor = QStringLiteral("#00FFFF");
    configuredWindow.windowChrome_->setPreferences(configuredWindow.preferences_);
    configuredWindow.windowChrome_->updateWindowBorder();
    QCoreApplication::processEvents();
    configuredWindow.canvas_->showActualSize();
    QImage borderRender(configuredWindow.size(), QImage::Format_ARGB32_Premultiplied);
    borderRender.fill(Qt::black);
    configuredWindow.render(&borderRender);
    const QPoint canvasCenter = configuredWindow.canvas_->mapTo(
        &configuredWindow, configuredWindow.canvas_->rect().center());
    if (borderRender.pixelColor(1, 1) != QColor(QStringLiteral("#00FFFF")) ||
        borderRender.pixelColor(canvasCenter) != QColor(Qt::red)) {
        return fail(54);
    }
    configuredWindow.preferences_.showWindowBorder = false;
    configuredWindow.windowChrome_->setPreferences(configuredWindow.preferences_);
    configuredWindow.windowChrome_->updateWindowBorder();
    QCoreApplication::processEvents();

    configuredWindow.canvas_->setSystemMoveHandler([] { return false; });
    const QPoint windowStart = configuredWindow.pos();
    const QPointF dragStart(configuredWindow.canvas_->width() / 2.0,
                            configuredWindow.canvas_->height() / 2.0);
    const QPointF globalStart(configuredWindow.canvas_->mapToGlobal(dragStart.toPoint()));
    const QPointF dragDelta(24.0, 18.0);
    const QPointF dragEnd = dragStart + dragDelta;
    const QPointF globalEnd = globalStart + dragDelta;
    QMouseEvent press(QEvent::MouseButtonPress, dragStart, globalStart, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(configuredWindow.canvas_, &press);
    QMouseEvent move(QEvent::MouseMove, dragEnd, globalEnd, Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QCoreApplication::sendEvent(configuredWindow.canvas_, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, dragEnd, globalEnd, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(configuredWindow.canvas_, &release);
    QCoreApplication::processEvents();
    if (configuredWindow.pos() != windowStart + QPoint(24, 18)) {
        return fail(6);
    }

    QAction *keepMenuBarAction = configuredWindow.findChild<QAction *>(
        QStringLiteral("keepMenuBarVisibleAction"));
    if (keepMenuBarAction == nullptr || !keepMenuBarAction->isCheckable() ||
        !keepMenuBarAction->isChecked() || !configuredWindow.windowChrome_->menuBar()->isVisible()) {
        return fail(7);
    }
    const int reservedImageHeight = configuredWindow.canvas_->height();
    keepMenuBarAction->setChecked(false);
    if (configuredWindow.preferences_.alwaysShowMenuBar || keepMenuBarAction->isChecked()) {
        return fail(8);
    }
    QCoreApplication::processEvents();
    if (configuredWindow.canvas_->height() <= reservedImageHeight ||
        !configuredWindow.canvas_->geometry().intersects(
            configuredWindow.windowChrome_->chromePanel()->geometry()) ||
        !configuredWindow.canvas_->geometry().intersects(
            configuredWindow.windowChrome_->overlayStatusBar()->geometry()) ||
        !configuredWindow.windowChrome_->overlayStatusBar()->isVisible() ||
        !configuredWindow.statusBar()->isHidden()) {
        return fail(56);
    }
    // The media controls sit above the status bar drawn over the image.
    {
        const QStatusBar *overlayStatus = configuredWindow.windowChrome_->overlayStatusBar();
        const QRect statusInWindow(overlayStatus->mapTo(&configuredWindow, QPoint(0, 0)),
                                   overlayStatus->size());
        const QRect controlsInWindow(
            configuredWindow.mediaControlPanel_->mapTo(&configuredWindow, QPoint(0, 0)),
            configuredWindow.mediaControlPanel_->size());
        if (controlsInWindow.intersects(statusInWindow) ||
            controlsInWindow.bottom() >= statusInWindow.top()) {
            return fail(91);
        }
    }
    const QPoint originalMenuPosition = configuredWindow.windowChrome_->menuBar()->mapToGlobal(
        configuredWindow.windowChrome_->menuBar()->rect().center());
    const QPoint originalTitlePosition = configuredWindow.windowChrome_->titleBar()->mapToGlobal(
        configuredWindow.windowChrome_->titleBar()->rect().center());
    const QPoint belowMenuPosition = originalMenuPosition
        + QPoint(0, configuredWindow.windowChrome_->menuBar()->height() + 20);
    const QPoint awayPosition = configuredWindow.mapToGlobal(QPoint(200, 100));
    const int exifTopInset = configuredWindow.windowChrome_->imageInformationTopInset();
    if (exifTopInset <= 0) {
        return fail(60);
    }
    configuredWindow.windowChrome_->menuBarAutoHide()->hideIfPointerAway(awayPosition);
    QCoreApplication::processEvents();
    if (configuredWindow.windowChrome_->menuBar()->isVisible() || !configuredWindow.windowChrome_->titleBar()->isHidden() ||
        !configuredWindow.statusBar()->isHidden() ||
        !configuredWindow.windowChrome_->overlayStatusBar()->isHidden() ||
        configuredWindow.windowChrome_->imageInformationTopInset() != exifTopInset ||
        !configuredWindow.compactImageCounter_->isVisible() ||
        configuredWindow.compactImageCounter_->text() != QStringLiteral("1/2") ||
        configuredWindow.winId() != initialWindowId) {
        return fail(9);
    }
    // The hidden menu should be reachable across its original on-screen area,
    // while hovering over the image below that area should leave it hidden.
    configuredWindow.windowChrome_->menuBarAutoHide()->updateForPointer(belowMenuPosition);
    if (!configuredWindow.windowChrome_->menuBar()->isHidden()) {
        return fail(84);
    }
    configuredWindow.windowChrome_->menuBarAutoHide()->updateForPointer(originalMenuPosition);
    if (configuredWindow.windowChrome_->menuBar()->isHidden() ||
        configuredWindow.windowChrome_->titleBar()->isHidden()) {
        return fail(85);
    }
    configuredWindow.windowChrome_->menuBarAutoHide()->hideIfPointerAway(awayPosition);
    if (!configuredWindow.windowChrome_->menuBar()->isHidden() ||
        !configuredWindow.windowChrome_->titleBar()->isHidden()) {
        return fail(86);
    }
    // Entering the window clears the outside-pointer state. A direct call to the
    // hover handler alone cannot represent re-entry after a surface leave.
    const QPoint localTitlePosition = configuredWindow.mapFromGlobal(originalTitlePosition);
    QEnterEvent reenterAtTitle{QPointF(localTitlePosition), QPointF(localTitlePosition),
                               QPointF(originalTitlePosition)};
    QCoreApplication::sendEvent(&configuredWindow, &reenterAtTitle);
    if (configuredWindow.windowChrome_->menuBar()->isHidden() ||
        configuredWindow.windowChrome_->titleBar()->isHidden()) {
        // Record enough geometry to distinguish a missing layout, an inactive
        // window, an open popup and a genuine reveal-zone calculation error.
        const auto *central = configuredWindow.windowChrome_->centralContainer();
        QString details;
        {
            QDebug diagnostic(&details);
            diagnostic << "title-area re-entry did not reveal the menu/title bar"
                       << "eventGlobal=" << originalTitlePosition
                       << "eventLocalMainWindow=" << localTitlePosition
                       << "eventLocalCentral=" << central->mapFromGlobal(originalTitlePosition)
                       << "windowVisible=" << configuredWindow.isVisible()
                       << "windowGeometry=" << configuredWindow.geometry()
                       << "frameGeometry=" << configuredWindow.frameGeometry()
                       << "centralVisible=" << central->isVisible()
                       << "centralGeometry=" << central->geometry()
                       << "centralLayoutGeometry=" << central->layout()->geometry()
                       << "centralContentRect=" << central->layout()->contentsRect()
                       << "titleHeight="
                       << configuredWindow.windowChrome_->titleBar()->sizeHint().height()
                       << "menuHeight="
                       << configuredWindow.windowChrome_->menuBar()->sizeHint().height()
                       << "menuHidden=" << configuredWindow.windowChrome_->menuBar()->isHidden()
                       << "titleHidden=" << configuredWindow.windowChrome_->titleBar()->isHidden()
                       << "activePopup=" << (QApplication::activePopupWidget() != nullptr)
                       << "activeModal=" << (QApplication::activeModalWidget() != nullptr);
        }
        return fail(87, details);
    }
    // The reveal-zone calculation and overlay positioning must use the same
    // content bounds, even when Qt has not assigned a geometry to the layout.
    const QWidget *central = configuredWindow.windowChrome_->centralContainer();
    const QRect expectedContent =
        central->rect().marginsRemoved(central->layout()->contentsMargins());
    const QRect actualChrome = configuredWindow.windowChrome_->chromePanel()->geometry();
    if (actualChrome.x() != expectedContent.x() ||
        actualChrome.y() != expectedContent.y() ||
        actualChrome.width() != expectedContent.width()) {
        QString details;
        QDebug(&details) << "overlay chrome does not cover the central content bounds"
                         << "expectedContent=" << expectedContent
                         << "actualChrome=" << actualChrome
                         << "layoutGeometry=" << central->layout()->geometry();
        return fail(92, details);
    }
    configuredWindow.windowChrome_->menuBarAutoHide()->hideIfPointerAway(awayPosition);
    if (!configuredWindow.windowChrome_->menuBar()->isHidden()) {
        return fail(88);
    }

    const QPoint expectedCounterPosition(
        12, std::max(12, configuredWindow.canvas_->height() -
                             configuredWindow.compactImageCounter_->height() - 12));
    if (configuredWindow.compactImageCounter_->pos() != expectedCounterPosition) {
        return fail(18);
    }
    if (!configuredWindow.navigationController_->sequence().next()) {
        return fail(14);
    }
    configuredWindow.updateStatus();
    if (configuredWindow.compactImageCounter_->text() != QStringLiteral("2/2")) {
        return fail(15);
    }
    const QPoint revealPosition = configuredWindow.mapToGlobal(QPoint(20, 2));
    configuredWindow.windowChrome_->menuBarAutoHide()->updateForPointer(revealPosition);
    if (!configuredWindow.windowChrome_->menuBar()->isVisible() || configuredWindow.windowChrome_->titleBar()->isHidden() ||
        !configuredWindow.statusBar()->isHidden() ||
        configuredWindow.windowChrome_->overlayStatusBar()->isHidden() ||
        configuredWindow.compactImageCounter_->isVisible() ||
        configuredWindow.winId() != initialWindowId) {
        return fail(10);
    }
    settings.sync();
    if (ketupaview::ViewerPreferences::load(settings).alwaysShowMenuBar) {
        return fail(11);
    }
    keepMenuBarAction->setChecked(true);
    QCoreApplication::processEvents();
    if (!configuredWindow.preferences_.alwaysShowMenuBar ||
        configuredWindow.canvas_->height() != reservedImageHeight ||
        configuredWindow.windowChrome_->imageInformationTopInset() != 0 ||
        configuredWindow.canvas_->geometry().intersects(
            configuredWindow.windowChrome_->chromePanel()->geometry()) ||
        !configuredWindow.windowChrome_->overlayStatusBar()->isHidden() ||
        configuredWindow.statusBar()->isHidden()) {
        return fail(16);
    }
    keepMenuBarAction->setChecked(false);
    configuredWindow.preferences_.hideTitleBarWithMenuBar = false;
    configuredWindow.preferences_.hideStatusBarWithMenuBar = false;
    configuredWindow.windowChrome_->menuBar()->hide();
    configuredWindow.windowChrome_->setPreferences(configuredWindow.preferences_);
    configuredWindow.windowChrome_->updateAutoHideChrome();
    if (configuredWindow.windowChrome_->titleBar()->isHidden() ||
        configuredWindow.windowChrome_->overlayStatusBar()->isHidden() ||
        configuredWindow.compactImageCounter_->isVisible()) {
        return fail(17);
    }

    configuredWindow.preferences_.hideTitleBarWithMenuBar = true;
    configuredWindow.preferences_.hideStatusBarWithMenuBar = true;
    configuredWindow.windowChrome_->menuBar()->hide();
    configuredWindow.windowChrome_->setPreferences(configuredWindow.preferences_);
    configuredWindow.windowChrome_->updateAutoHideChrome();
    bool contextMenuKeptChromeHidden = false;
    QTimer::singleShot(0, &configuredWindow, [&configuredWindow, &contextMenuKeptChromeHidden] {
        QWidget *popup = QApplication::activePopupWidget();
        if (popup == nullptr) {
            return;
        }
        const QPoint pointerPosition = configuredWindow.canvas_->mapToGlobal(
            configuredWindow.canvas_->rect().center());
        configuredWindow.windowChrome_->menuBarAutoHide()->updateForPointer(pointerPosition);
        configuredWindow.windowChrome_->menuBarAutoHide()->hideIfPointerAway(pointerPosition);
        contextMenuKeptChromeHidden = configuredWindow.windowChrome_->menuBar()->isHidden() &&
                                      configuredWindow.windowChrome_->titleBar()->isHidden() &&
                                      configuredWindow.windowChrome_->overlayStatusBar()->isHidden();
        popup->close();
    });
    const QPoint contextMenuPosition = configuredWindow.canvas_->rect().center();
    QContextMenuEvent contextEvent(
        QContextMenuEvent::Mouse, contextMenuPosition,
        configuredWindow.canvas_->mapToGlobal(contextMenuPosition));
    QCoreApplication::sendEvent(configuredWindow.canvas_, &contextEvent);
    if (!contextEvent.isAccepted() || !contextMenuKeptChromeHidden) {
        return fail(21);
    }

    QAction *exitAction = configuredWindow.findChild<QAction *>(QStringLiteral("exitAction"));
    if (exitAction == nullptr) {
        return fail(19);
    }
    const auto openPreferences = [&configuredWindow] {
        configuredWindow.commands_->dispatch(ketupaview::ViewerCommand::OpenPreferences);
    };
    const auto persistedAppearance = [&settingsPath] {
        QSettings savedSettings(settingsPath, QSettings::IniFormat);
        savedSettings.sync();
        return ketupaview::ViewerPreferences::load(savedSettings).appearanceMode;
    };
    if (!chooseAppearanceThroughPreferencesDialog(
            &configuredWindow, openPreferences, ketupaview::AppearanceMode::Dark,
            ketupaview::AppearanceMode::Light, false) ||
        configuredWindow.preferences_.appearanceMode != ketupaview::AppearanceMode::Dark ||
        persistedAppearance() != ketupaview::AppearanceMode::Dark) {
        return fail(71);
    }
    if (!chooseAppearanceThroughPreferencesDialog(
            &configuredWindow, openPreferences, ketupaview::AppearanceMode::Dark,
            ketupaview::AppearanceMode::Light, true) ||
        configuredWindow.preferences_.appearanceMode != ketupaview::AppearanceMode::Light ||
        persistedAppearance() != ketupaview::AppearanceMode::Light) {
        return fail(72);
    }
#if defined(Q_OS_WIN)
    if (QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light) {
        return fail(73);
    }
#endif
    {
        MainWindow restartedLightWindow(nullptr, settingsPath);
        if (restartedLightWindow.preferences_.appearanceMode !=
            ketupaview::AppearanceMode::Light) {
            return fail(74);
        }
    }
    if (!chooseAppearanceThroughPreferencesDialog(
            &configuredWindow, openPreferences, ketupaview::AppearanceMode::Light,
            ketupaview::AppearanceMode::Dark, true) ||
        configuredWindow.preferences_.appearanceMode != ketupaview::AppearanceMode::Dark ||
        persistedAppearance() != ketupaview::AppearanceMode::Dark) {
        return fail(75);
    }
    {
        MainWindow restartedDarkWindow(nullptr, settingsPath);
        if (restartedDarkWindow.preferences_.appearanceMode !=
            ketupaview::AppearanceMode::Dark) {
            return fail(76);
        }
    }
    // Simulate the pointer leaving a Wayland surface while the global cursor
    // position still refers to its last position over the menu bar.
    configuredWindow.preferences_.alwaysShowMenuBar = false;
    configuredWindow.windowChrome_->applyPreferences(configuredWindow.preferences_);
    auto *menuBar = configuredWindow.windowChrome_->menuBar();
    auto *menuTimer = configuredWindow.windowChrome_->findChild<QTimer *>(
        QStringLiteral("menuBarAutoHideTimer"));
    if (menuTimer == nullptr || menuTimer->interval() != 1000) {
        return fail(77);
    }
    // Modal Preferences dialogs can leave the main window in the
    // pointer-outside state. A direct hover update is deliberately ignored
    // until Qt delivers an Enter event, so establish re-entry before the
    // Wayland leave/return scenario being tested below.
    const QPoint reenterGlobal =
        configuredWindow.windowChrome_->centralContainer()->mapToGlobal(QPoint(20, 2));
    const QPoint reenterLocal = configuredWindow.mapFromGlobal(reenterGlobal);
    QEnterEvent initialReenter{QPointF(reenterLocal), QPointF(reenterLocal),
                               QPointF(reenterGlobal)};
    QCoreApplication::sendEvent(&configuredWindow, &initialReenter);

    // Obtain the menu center only after it has been revealed; a hidden
    // widget's geometry is not necessarily a reliable input coordinate.
    const QPoint menuPosition = menuBar->mapToGlobal(menuBar->rect().center());
    configuredWindow.windowChrome_->menuBarAutoHide()->updateForPointer(menuPosition);
    if (!menuBar->isVisible() || menuTimer->isActive()) {
        QString details;
        QDebug(&details) << "Wayland auto-hide setup did not leave the menu visible"
                         << "reenterGlobal=" << reenterGlobal
                         << "menuPosition=" << menuPosition
                         << "menuVisible=" << menuBar->isVisible()
                         << "menuGeometry=" << menuBar->geometry()
                         << "timerActive=" << menuTimer->isActive()
                         << "timerInterval=" << menuTimer->interval()
                         << "windowVisible=" << configuredWindow.isVisible()
                         << "frameGeometry=" << configuredWindow.frameGeometry()
                         << "centralGeometry="
                         << configuredWindow.windowChrome_->centralContainer()->geometry()
                         << "activePopup=" << (QApplication::activePopupWidget() != nullptr);
        return fail(78, details);
    }
    QEvent leaveEvent(QEvent::Leave);
    QCoreApplication::sendEvent(&configuredWindow, &leaveEvent);
    if (!menuTimer->isActive()) {
        return fail(79);
    }
    const int countdownRemaining = menuTimer->remainingTime();
    configuredWindow.windowChrome_->menuBarAutoHide()->updateForPointer(menuPosition);
    if (!menuTimer->isActive() || menuTimer->remainingTime() > countdownRemaining) {
        return fail(80);
    }
    // The actual timeout is asynchronous; invoke its handler with the stale
    // position to verify that leaving the window overrides the cursor query.
    menuTimer->stop();
    configuredWindow.windowChrome_->menuBarAutoHide()->hideIfPointerAway(menuPosition);
    if (!menuBar->isHidden()) {
        return fail(81);
    }
    const QPoint localMenuPosition = configuredWindow.mapFromGlobal(menuPosition);
    QEnterEvent enterEvent{QPointF(localMenuPosition), QPointF(localMenuPosition),
                           QPointF(menuPosition)};
    QCoreApplication::sendEvent(&configuredWindow, &enterEvent);
    if (menuBar->isHidden() || menuTimer->isActive()) {
        return fail(82);
    }
    configuredWindow.preferences_.alwaysShowMenuBar = true;
    configuredWindow.windowChrome_->applyPreferences(configuredWindow.preferences_);
    if (menuBar->isHidden() || menuTimer->isActive()) {
        return fail(83);
    }
    configuredWindow.preferences_.menuBarHideDelaySeconds = 5;
    configuredWindow.windowChrome_->applyPreferences(configuredWindow.preferences_);
    if (menuTimer->interval() != 5000) {
        return fail(89);
    }
    configuredWindow.preferences_.menuBarHideDelaySeconds = 0;
    configuredWindow.windowChrome_->applyPreferences(configuredWindow.preferences_);
    if (menuTimer->interval() != 0) {
        return fail(90);
    }
    // Changing the window flags hides the window; it must come back. Last,
    // because the recreated native window may not be activated again (on
    // Windows, a process without the foreground cannot activate it), and
    // the shortcut steps above need an active window.
    configuredWindow.preferences_.alwaysOnTop = true;
    configuredWindow.applyPreferences();
    if (!configuredWindow.isVisible() ||
        !configuredWindow.windowFlags().testFlag(Qt::WindowStaysOnTopHint)) {
        return fail(92);
    }
    configuredWindow.preferences_.alwaysOnTop = false;
    configuredWindow.applyPreferences();
    if (!configuredWindow.isVisible() ||
        configuredWindow.windowFlags().testFlag(Qt::WindowStaysOnTopHint)) {
        return fail(93);
    }
    exitAction->trigger();
    if (!configuredWindow.isHidden()) {
        return fail(91, QStringLiteral("The Exit action did not hide the configured window"));
    }
    return true;
}
