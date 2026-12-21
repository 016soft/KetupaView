// Tests for themes: the built-in set, theme.ini parsing and its template, the
// file watcher, and that restyling the media controls, notifications and the
// EXIF box keeps their behavior.
// Set KETUPAVIEW_TEST_SCREENSHOT_DIR to also save a picture of each theme.
#include "image/image_information_overlay.h"
#include "theme/application_theme.h"
#include "theme/notification_style.h"
#include "theme/theme_file.h"
#include "theme/theme_store.h"
#include "theme/viewer_theme.h"
#include "overlays/loading_indicator.h"
#include "media_controls/media_control_panel.h"
#include "media_controls/media_control_style.h"
#include "overlays/toast_notification.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QSet>
#include <QSlider>
#include <QTemporaryDir>
#include <QStyleHints>
#include <QToolButton>

#include <functional>
#include <iostream>

using namespace ketupaview::ui::themes;
using ketupaview::ui::media_controls::panelStyleSheet;
using ketupaview::ui::media_controls::sliderStyleSheet;

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

ViewerTheme builtIn(const char *id)
{
    for (const ViewerTheme &theme : builtInThemes()) {
        if (theme.id == QLatin1String(id)) {
            return theme;
        }
    }
    return {};
}

bool builtIns()
{
    const QList<ViewerTheme> themes = builtInThemes();
    QSet<QString> ids;
    for (const ViewerTheme &theme : themes) {
        ids.insert(theme.id);
    }
    bool ok = check(themes.size() >= 4 && ids.size() == themes.size(),
                    "several built-in themes with distinct ids");
    ok &= check(themes.constFirst().id == u"compact" && themes.constFirst().name == u"Compact" &&
                    QLatin1String(DefaultThemeId) == u"compact",
                "compact is the first (default) theme");
    // Plain black is the original fixed look of every overlay.
    const ViewerTheme plain = builtIn("plain-black");
    ok &= check(plain.controls.height == 84 && plain.controls.maximumWidth == 520 &&
                    plain.controls.primaryButton == ButtonMetrics{42, 28} &&
                    plain.controls.utilityButton == ButtonMetrics{32, 20} &&
                    plain.controls.background == QColor(22, 25, 31, 245),
                "plain black keeps the original control metrics and colors");
    ok &= check(panelStyleSheet(plain.controls).contains(u"border: 2px solid rgba(0, 0, 0, 255)") &&
                    panelStyleSheet(plain.controls).contains(u"border-radius: 42px"),
                "plain black panel style matches the original pill");
    const QString slider = sliderStyleSheet(plain.controls);
    ok &= check(slider.contains(u"height: 8px") && slider.contains(u"margin: -4px 0") &&
                    slider.contains(u"border-radius: 7px"),
                "plain black slider style matches the original");
    ok &= check(notificationPanelStyleSheet(QStringLiteral("toast"), plain.notifications, 90) ==
                    u"QWidget#toast { background-color: rgba(22, 25, 31, 230); "
                    u"border: 2px solid rgba(0, 0, 0, 255); border-radius: 10px; }",
                "plain black notifications match the original toast at 90% opacity");
    ok &= check(!plain.information.background && !plain.counter.textColor &&
                    plain.information.cornerRadius == 5 && plain.counter.cornerRadius == 4,
                "the EXIF box and counter follow Dark/Light by default");
    ThemeCatalog catalog;
    catalog.themes = themes;
    ok &= check(catalog.theme(QStringLiteral("missing")).id == u"compact",
                "an unknown theme falls back to the default");
    return ok;
}

bool parsing()
{
    const ThemeCatalog catalog = parseThemes(QStringLiteral(
        "﻿# comment\n"
        "orphan = 1\n"
        "[Plain-Black]\n"
        "controls.position = top-right\n"
        "controls.edge-margin = 24\n"
        "[mine]\n"
        "name = \"My theme\"\n"
        "controls.background = rgba(1, 2, 3, 50%)\n"
        "base = ocean\n"
        "controls.button-radius = round\n"
        "controls.corner-radius = 4\n"
        "controls.separators = no\n"
        "controls.height = 9999\n"
        "controls.colour = red\n"
        "controls.icon-color = not-a-color\n"
        "[bad name!]\n"
        "controls.height = 50\n"
        "[mine]\n"
        "controls.border-width = 3\n"
        "[other]\n"
        "base = nowhere\n"
        "no equals sign\n"
        "[notes]\n"
        "notification.position = top-center\n"
        "notification.background = #102030\n"
        "notification.corner-radius = 3\n"
        "information.background = rgba(10, 20, 30, 200)\n"
        "information.text-color = auto\n"
        "information.margin = 30\n"
        "counter.text-color = yellow\n"
        "counter.shadow-color = red\n"));
    bool ok = true;
    const ViewerTheme plain = catalog.theme(QStringLiteral("plain-black"));
    ok &= check(plain.controls.position == PanelPosition::TopRight &&
                    plain.controls.edgeMargin == 24 && plain.name == u"Plain black" &&
                    plain.controls.height == 84,
                "a built-in section adjusts only the keys it sets");
    ok &= check(catalog.themes.at(1).id == u"plain-black", "adjusted built-ins keep their place");
    const ViewerTheme mine = catalog.theme(QStringLiteral("mine"));
    const ViewerTheme ocean = builtIn("ocean");
    ok &= check(mine.id == u"mine" && mine.name == u"My theme", "custom id and quoted name");
    ok &= check(mine.controls.borderColor == ocean.controls.borderColor &&
                    mine.controls.iconColor == ocean.controls.iconColor &&
                    mine.notifications == ocean.notifications,
                "base applies first wherever it appears; invalid values keep the base");
    ok &= check(mine.controls.background == QColor(1, 2, 3, 128),
                "rgba() with a percentage alpha");
    ok &= check(mine.controls.buttonRadius == RoundRadius && mine.controls.cornerRadius == 4 &&
                    !mine.controls.showSeparators && mine.controls.height == ocean.controls.height,
                "round radius, numbers, booleans; out-of-range height ignored");
    ok &= check(mine.controls.borderWidth == 3, "a repeated section continues the earlier one");
    ok &= check(catalog.contains(QStringLiteral("other")) &&
                    !catalog.contains(QStringLiteral("bad name!")),
                "invalid section names are skipped");
    const ViewerTheme notes = catalog.theme(QStringLiteral("notes"));
    ok &= check(notes.controls == builtIn("compact").controls,
                "a new theme starts from the default theme");
    ok &= check(notes.notifications.position == NotificationPosition::TopCenter &&
                    notes.notifications.background == QColor(0x10, 0x20, 0x30) &&
                    notes.notifications.cornerRadius == 3,
                "notification keys");
    ok &= check(notes.information.background == QColor(10, 20, 30, 200) &&
                    !notes.information.textColor && notes.information.margin == 30 &&
                    notes.counter.textColor == QColor(Qt::yellow),
                "EXIF box and counter keys, auto colors");
    const QString warnings = catalog.warnings.join(QLatin1Char('\n'));
    ok &= check(catalog.warnings.size() == 8 && warnings.contains(u"Line 2:") &&
                    warnings.contains(u"\"controls.colour\"") &&
                    warnings.contains(u"not-a-color") && warnings.contains(u"9999") &&
                    warnings.contains(u"nowhere") && warnings.contains(u"Line 22:") &&
                    warnings.contains(u"\"counter.shadow-color\""),
                "each problem is reported with its line");
    return ok;
}

bool templateFile()
{
    const QString text = themeFileTemplate();
    const ThemeCatalog commented = parseThemes(text);
    bool ok = check(commented.warnings.isEmpty() && commented.themes == builtInThemes(),
                    "the template changes nothing until uncommented");

    // Uncommenting the full example gives exactly the default values, so
    // every key in the template is valid and documented.
    QString example;
    bool inExample = false;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (line == u"# [my-theme]") {
            inExample = true;
        }
        if (inExample && line.startsWith(u"# ") && !line.startsWith(u"# ;")) {
            example += line.mid(2) + QLatin1Char('\n');
        }
    }
    const ThemeCatalog uncommented = parseThemes(example);
    ViewerTheme expected = builtInThemes().constFirst();
    expected.id = QStringLiteral("my-theme");
    expected.name = QStringLiteral("My theme");
    ok &= check(uncommented.warnings.isEmpty() &&
                    uncommented.theme(QStringLiteral("my-theme")) == expected &&
                    example.contains(u"notification.spinner-color") &&
                    example.contains(u"information.shadow-color = auto") &&
                    example.contains(u"counter.margin"),
                "the template's key list round-trips the default theme");

    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("sub/theme.ini"));
    ok &= check(directory.isValid() && ensureThemeFile(path) && QFile::exists(path),
                "the template is written when the file is missing");
    QFile file(path);
    (void)file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    file.write("[light]\ncontrols.position = top-left\n");
    file.close();
    ok &= check(ensureThemeFile(path) &&
                    loadThemes(path).theme(QStringLiteral("light")).controls.position ==
                        PanelPosition::TopLeft &&
                    loadThemes(path).fileExists,
                "an existing file is never overwritten and is loaded");
    ok &= check(themeFilePath(directory.filePath(QStringLiteral("KetupaView.ini")))
                    .endsWith(u"/theme.ini"),
                "theme.ini sits next to the settings file");
    return ok;
}

bool writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(contents) == contents.size();
}

bool waitFor(const std::function<bool()> &condition, int timeoutMilliseconds = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMilliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return condition();
}

bool storeWatchesFile()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("theme.ini"));
    ThemeStore store(path);
    int changes = 0;
    QObject::connect(&store, &ThemeStore::changed, [&changes] { ++changes; });
    bool ok = check(!store.catalog().fileExists && !store.catalog().contains(QStringLiteral("a")),
                    "a missing file gives the built-in themes");
    ok &= check(writeFile(path, "[a]\ncontrols.height = 70\n") &&
                    waitFor([&] { return store.catalog().contains(QStringLiteral("a")); }) &&
                    changes >= 1,
                "creating the file is noticed");
    // Replace the file, as many editors do when saving.
    const QString replacement = directory.filePath(QStringLiteral("new.ini"));
    ok &= check(writeFile(replacement, "[a]\ncontrols.height = 72\n") && QFile::remove(path) &&
                    QFile::rename(replacement, path) &&
                    waitFor([&] {
                        return store.catalog().theme(QStringLiteral("a")).controls.height == 72;
                    }),
                "a replaced file is reloaded");
    const int before = changes;
    ok &= check(writeFile(directory.filePath(QStringLiteral("KetupaView.ini")), "x") &&
                    !waitFor([&] { return changes != before; }, 700),
                "other files in the folder cause no change");
    return ok;
}

bool panelRestyling()
{
    QWidget canvas;
    canvas.resize(900, 600);
    int nextPages = 0;
    MediaControlPanel::Callbacks callbacks;
    callbacks.navigatePage = [&nextPages](bool forward) { nextPages += forward ? 1 : 0; };
    auto *panel = new MediaControlPanel(&canvas, callbacks);
    canvas.show();
    panel->show();
    panel->updateSequenceState(3, 0, true);
    const QList<QObject *> childrenBefore = panel->findChildren<QObject *>();

    const MediaControlTheme compactDefault = builtIn("compact").controls;
    auto *next = panel->findChild<QToolButton *>(QStringLiteral("mediaNextImageButton"));
    auto *zoom = panel->findChild<QToolButton *>(QStringLiteral("mediaZoomInButton"));
    bool ok = check(panel->theme() == compactDefault && next->size() == QSize(34, 34) &&
                        zoom->size() == QSize(26, 26),
                    "new panels start with the compact look");

    // Compact gives both seek bars the whole panel width.
    auto *scrubber = panel->findChild<QSlider *>(QStringLiteral("mediaImageScrubber"));
    const int innerWidth = panel->width() - 2 * compactDefault.horizontalPadding;
    ok &= check(scrubber->width() == innerWidth && scrubber->y() < zoom->y(),
                "compact puts the image slider in a full-width row above the buttons");
    panel->setVideoMode(true);
    auto *seekBar = panel->findChild<QSlider *>(QStringLiteral("videoPositionSlider"));
    auto *playPause = panel->findChild<QToolButton *>(QStringLiteral("videoPlayPauseButton"));
    ok &= check(seekBar->width() == innerWidth &&
                    seekBar->mapTo(panel, QPoint()).y() < playPause->mapTo(panel, QPoint()).y() &&
                    panel->height() >= panel->layout()->minimumSize().height() &&
                    panel->height() == compactDefault.height + compactDefault.videoRowHeight,
                "compact gives the video seek bar its own full-width row");
    panel->setVideoMode(false);

    MediaControlTheme compact = compactDefault;
    compact.position = PanelPosition::TopRight;
    panel->setTheme(compact);
    ok &= check(panel->height() >= compact.height && panel->width() == compact.maximumWidth &&
                    panel->geometry().right() == canvas.width() - compact.edgeMargin - 1 &&
                    panel->y() == compact.verticalInset,
                "the theme sets size and position");
    bool separatorsHidden = true;
    for (const QFrame *frame : panel->findChildren<QFrame *>()) {
        if (frame->frameShape() == QFrame::VLine && frame->isVisibleTo(panel)) {
            separatorsHidden = false;
        }
    }
    ok &= check(separatorsHidden, "separators follow the theme");

    next->click();
    ok &= check(nextPages == 1 && next->isEnabled(), "buttons keep working after a theme change");
    ok &= check(panel->findChildren<QObject *>().size() == childrenBefore.size(),
                "restyling keeps the same widgets");

    const MediaControlTheme plain = builtIn("plain-black").controls;
    panel->setTheme(plain);
    ok &= check(next->size() == QSize(42, 42) && panel->height() == 84 &&
                    panel->y() == canvas.height() - 84 - 18 &&
                    scrubber->width() == panel->width() - 2 * plain.horizontalPadding,
                "plain black keeps its buttons and height with a full-width slider");
    MediaControlTheme inline_ = plain;
    inline_.fullWidthSliders = false;
    panel->setTheme(inline_);
    ok &= check(scrubber->width() <= plain.sliderMaximumWidth && scrubber->y() > 0 &&
                    scrubber->x() > next->width(),
                "full-width-sliders = no puts the slider back between the buttons");
    panel->setTheme(plain);
    panel->setWindowBarInsets(40, 25);
    ok &= check(panel->y() == canvas.height() - 84 - 18 - 25,
                "bottom positions stay above a status bar drawn over the image");
    MediaControlTheme low = plain;
    low.avoidWindowBars = false;
    panel->setTheme(low);
    ok &= check(panel->y() == canvas.height() - 84 - 18,
                "avoid-window-bars = no measures from the canvas edge");
    panel->setTheme(compact);
    ok &= check(panel->y() == 40 + compact.verticalInset,
                "top positions stay below the title and menu bars");
    panel->setTheme(plain);
    panel->setWindowBarInsets(0, 0);
    panel->setVideoMode(true);
    ok &= check(panel->height() == 84 + plain.videoRowHeight,
                "the video row height comes from the theme");
    panel->setVideoMode(false);

    // Every built-in theme's heights match what its layout needs, so the
    // controls are neither squeezed nor padded, with or without a video.
    bool heightsMatch = true;
    for (const ViewerTheme &theme : builtInThemes()) {
        panel->setTheme(theme.controls);
        const bool imageHeight = panel->height() == theme.controls.height &&
                                 panel->layout()->minimumSize().height() == theme.controls.height;
        panel->setVideoMode(true);
        const int videoTotal = theme.controls.height + theme.controls.videoRowHeight;
        const bool videoHeight = panel->height() == videoTotal &&
                                 panel->layout()->minimumSize().height() == videoTotal;
        panel->setVideoMode(false);
        if (!imageHeight || !videoHeight) {
            heightsMatch = false;
            std::cout << "  " << theme.id.toStdString() << ": image "
                      << panel->layout()->minimumSize().height() << " vs "
                      << theme.controls.height << '\n';
        }
        auto *seek = panel->findChild<QSlider *>(QStringLiteral("videoPositionSlider"));
        panel->setVideoMode(true);
        heightsMatch &= seek->width() == panel->width() - 2 * theme.controls.horizontalPadding;
        if (panel->layout()->minimumSize().height() != videoTotal) {
            std::cout << "  " << theme.id.toStdString() << ": video "
                      << panel->layout()->minimumSize().height() << " vs " << videoTotal << '\n';
        }
        panel->setVideoMode(false);
    }
    ok &= check(heightsMatch, "every theme uses full-width sliders at its layout's height");
    return ok;
}

bool notificationRestyling()
{
    QWidget canvas;
    canvas.resize(900, 600);
    auto *toast = new ToastNotification(&canvas);
    auto *loading = new LoadingIndicator(&canvas, toast, LoadingIndicatorTiming{0, 0, 60000});
    canvas.show();
    toast->setPreferences(true, 100);
    toast->showToast(QStringLiteral("Copied to the clipboard"));
    loading->setBusy(QStringLiteral("Loading"), QStringLiteral("page.png"));
    bool ok = check(waitFor([loading] { return loading->isVisible(); }),
                    "the loading indicator shows");
    const NotificationTheme compact = builtIn("compact").notifications;
    ok &= check(toast->x() + toast->width() == canvas.width() - compact.edgeInset + 1 &&
                    toast->y() == compact.edgeInset &&
                    loading->y() > toast->geometry().bottom(),
                "notifications start top-right with the compact insets, stacked");

    NotificationTheme theme = builtIn("ocean").notifications;
    theme.position = NotificationPosition::TopLeft;
    theme.edgeInset = 30;
    toast->setTheme(theme);
    loading->setTheme(theme);
    ok &= check(toast->x() == 30 && toast->y() == 30 && loading->x() == 30 &&
                    loading->y() > toast->geometry().bottom(),
                "position and inset come from the theme, the indicator stays below");
    ok &= check(toast->styleSheet().contains(u"rgba(13, 29, 50, 255)") &&
                    toast->styleSheet().contains(u"rgba(230, 240, 255, 255)") &&
                    loading->styleSheet().contains(u"rgba(160, 190, 225, 255)"),
                "colors come from the theme");
    toast->setPreferences(true, 50);
    ok &= check(toast->styleSheet().contains(u"rgba(13, 29, 50, 128)") && toast->isVisible(),
                "the opacity preference scales the theme background");
    theme.position = NotificationPosition::TopCenter;
    toast->setTheme(theme);
    ok &= check(std::abs(toast->x() + toast->width() / 2 - canvas.width() / 2) <= 1,
                "top-center centers the toast");
    return ok;
}

QColor paintedInformationBox(const OverlayBoxTheme &theme, ketupaview::AppearanceMode mode,
                             int opacityPercent)
{
    QImage image(400, 300, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter painter(&image);
    ketupaview::ui::detail::paintImageInformationOverlay(
        painter, image.rect(), QApplication::font(), QStringLiteral("Camera\nLens"),
        ketupaview::ImageInformationPosition::TopLeft, opacityPercent, 0, mode, theme);
    painter.end();
    // Just inside the box's top-left corner, clear of the rounding and text.
    return image.pixelColor(theme.margin + theme.cornerRadius + 1, theme.margin + 1);
}

bool informationBox()
{
    OverlayBoxTheme theme;
    theme.background = QColor(200, 0, 0);
    theme.cornerRadius = 0;
    theme.margin = 20;
    bool ok = check(paintedInformationBox(theme, ketupaview::AppearanceMode::Dark, 100) ==
                        QColor(200, 0, 0),
                    "the information box uses the theme background and margin");
    const QColor half = paintedInformationBox(theme, ketupaview::AppearanceMode::Dark, 50);
    ok &= check(half.red() > 90 && half.red() < 110 && half.green() == 0,
                "the image overlay opacity scales the theme background");
    theme.background.reset();
    const QColor automatic = paintedInformationBox(theme, ketupaview::AppearanceMode::Light, 100);
    ok &= check(automatic.red() > 200 && automatic.green() > 200,
                "an auto background follows the Light appearance");
    return ok;
}

void saveScreenshots(const QString &directory)
{
    QWidget canvas;
    canvas.resize(760, 420);
    canvas.setAttribute(Qt::WA_TranslucentBackground);
    auto *panel = new MediaControlPanel(&canvas, {});
    auto *toast = new ToastNotification(&canvas);
    auto *loading = new LoadingIndicator(&canvas, toast, LoadingIndicatorTiming{0, 0, 60000});
    auto *counter = new QLabel(QStringLiteral("3/12"), &canvas);
    canvas.show();
    panel->show();
    panel->updateSequenceState(12, 2, true);
    toast->setPreferences(true, 90);
    toast->showToast(QStringLiteral("Image copied to the clipboard"));
    loading->setBusy(QStringLiteral("Loading image"), QStringLiteral("holiday/IMG_2041.jpg"));
    waitFor([loading] { return loading->isVisible(); });
    for (const ViewerTheme &theme : builtInThemes()) {
        panel->setTheme(theme.controls);
        toast->setTheme(theme.notifications);
        loading->setTheme(theme.notifications);
        // The counter as WindowStatusDisplay styles it, at the dark surface.
        const QColor counterText = theme.counter.textColor.value_or(QColor(243, 244, 246));
        QColor counterBackground = theme.counter.background.value_or(QColor(22, 25, 31));
        counterBackground.setAlpha(counterBackground.alpha() * 70 / 100);
        counter->setStyleSheet(QStringLiteral("QLabel { color: %1; background-color: %2; "
                                              "border-radius: %3px; padding: %4px %5px; }")
                                   .arg(styleSheetRgba(counterText), styleSheetRgba(counterBackground))
                                   .arg(theme.counter.cornerRadius)
                                   .arg(theme.counter.verticalPadding)
                                   .arg(theme.counter.horizontalPadding));
        counter->adjustSize();
        counter->move(theme.counter.margin, canvas.height() - counter->height() - theme.counter.margin);
        QCoreApplication::processEvents();

        QImage image(canvas.size(), QImage::Format_ARGB32_Premultiplied);
        // A photo-like gradient shows how each theme reads over an image.
        QPainter painter(&image);
        QLinearGradient gradient(0, 0, image.width(), image.height());
        gradient.setColorAt(0, QColor(70, 110, 150));
        gradient.setColorAt(0.6, QColor(150, 140, 110));
        gradient.setColorAt(1, QColor(60, 70, 50));
        painter.fillRect(image.rect(), gradient);
        ketupaview::ui::detail::paintImageInformationOverlay(
            painter, image.rect(), QApplication::font(),
            QStringLiteral("Canon EOS R6\n35 mm · f/2.8 · 1/250 s · ISO 400"),
            ketupaview::ImageInformationPosition::TopLeft, 70, 0, ketupaview::AppearanceMode::Dark,
            theme.information);
        canvas.render(&painter, QPoint(), QRegion(), QWidget::DrawChildren);
        painter.end();
        image.save(QDir(directory).filePath(QStringLiteral("theme-%1.png").arg(theme.id)));
        panel->setVideoMode(true);
        QCoreApplication::processEvents();
        QImage video(canvas.size(), QImage::Format_ARGB32_Premultiplied);
        video.fill(QColor(60, 70, 80));
        QPainter videoPainter(&video);
        canvas.render(&videoPainter, QPoint(), QRegion(), QWidget::DrawChildren);
        videoPainter.end();
        video.save(QDir(directory).filePath(QStringLiteral("theme-%1-video.png").arg(theme.id)));
        panel->setVideoMode(false);
    }
}

} // namespace

// The one application appearance path sets the palette of the chosen mode
// (and, on Windows, the matching Qt color-scheme hint first).
bool applicationAppearance()
{
    bool ok = true;
    for (const auto mode : {ketupaview::AppearanceMode::Light, ketupaview::AppearanceMode::Dark}) {
        const ketupaview::ui::ThemeColors colors = ketupaview::ui::applyApplicationAppearance(mode);
        const ketupaview::ui::ThemeColors expected = ketupaview::ui::themeColors(mode);
        ok &= check(colors.surface == expected.surface &&
                        QApplication::palette().color(QPalette::Window) == expected.surface &&
                        QApplication::palette().color(QPalette::WindowText) == expected.text,
                    "applyApplicationAppearance sets the palette of the chosen mode");
#if defined(Q_OS_WIN)
        ok &= check(QGuiApplication::styleHints()->colorScheme() ==
                        (mode == ketupaview::AppearanceMode::Light ? Qt::ColorScheme::Light
                                                                   : Qt::ColorScheme::Dark),
                    "applyApplicationAppearance sets the Windows color-scheme hint");
#endif
    }
    return ok;
}

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = builtIns();
    ok &= applicationAppearance();
    ok &= parsing();
    ok &= templateFile();
    ok &= storeWatchesFile();
    ok &= panelRestyling();
    ok &= notificationRestyling();
    ok &= informationBox();
    const QString screenshotDirectory = qEnvironmentVariable("KETUPAVIEW_TEST_SCREENSHOT_DIR");
    if (!screenshotDirectory.isEmpty()) {
        saveScreenshots(screenshotDirectory);
    }
    return ok ? 0 : 1;
}
