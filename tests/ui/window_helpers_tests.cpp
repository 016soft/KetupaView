// Tests for the widget-free helpers extracted from MainWindow: settings
// persistence, open-dialog filters, trace vocabulary, new-instance launch
// arguments and the user-visible text derived from viewer state.
#include "platform/new_instance_launcher.h"
#include "window/chrome_style_sheets.h"
#include "dialogs/open_source_dialogs.h"
#include "commands/viewer_command_trace.h"
#include "app/viewer_settings_store.h"
#include "window/viewer_text.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool settingsStoreRoundTrip()
{
    QTemporaryDir directory;
    const QString file = directory.filePath(QStringLiteral("settings.ini"));
    {
        QSettings legacy(file, QSettings::IniFormat);
        legacy.setValue(QStringLiteral("files/rememberedPages"), QStringLiteral("old"));
    }
    ketupaview::ui::ViewerSettingsStore store(file);
    auto preferences = ketupaview::ViewerPreferences::defaults();
    preferences.rememberLastDirectory = true;
    preferences.alwaysOnTop = true;
    store.savePreferences(preferences);
    store.saveOnClose(QByteArray("geometry"), directory.path(),
                      preferences.rememberLastDirectory);
    const auto startup = store.loadStartupState();
    bool ok = check(startup.geometry == QByteArray("geometry") &&
                        startup.lastDirectory == directory.path() &&
                        startup.preferences.alwaysOnTop &&
                        startup.positionStoreDirectory ==
                            QDir(directory.path()).filePath(QStringLiteral("collection-positions")),
                    "settings store restores geometry, last directory and preferences");
    ok &= check(!QSettings(file, QSettings::IniFormat)
                     .contains(QStringLiteral("files/rememberedPages")),
                "settings store removes the obsolete remembered-pages key");
    preferences.rememberLastDirectory = false;
    store.saveOnClose(QByteArray("geometry"), directory.path(),
                      preferences.rememberLastDirectory);
    ok &= check(store.loadStartupState().lastDirectory == QDir::homePath(),
                "an unremembered last directory falls back to home");
    preferences.rememberLastDirectory = true;
    store.saveOnClose(QByteArray("geometry"), directory.filePath(QStringLiteral("missing")),
                      preferences.rememberLastDirectory);
    ok &= check(store.loadStartupState().lastDirectory == QDir::homePath(),
                "a vanished last directory falls back to home");
    return ok;
}

// Two KetupaView windows ("Open as new instance") share one settings file and
// each holds the preferences it loaded at startup. A save from one window must
// not write back stale values for preferences the other window changed.
bool settingsStoreKeepsOtherInstanceChanges()
{
    QTemporaryDir directory;
    const QString file = directory.filePath(QStringLiteral("settings.ini"));
    ketupaview::ui::ViewerSettingsStore firstWindow(file);
    ketupaview::ui::ViewerSettingsStore secondWindow(file);
    auto firstPreferences = firstWindow.loadStartupState().preferences;
    auto secondPreferences = secondWindow.loadStartupState().preferences;

    firstPreferences.alwaysOnTop = true;
    firstWindow.savePreferences(firstPreferences);
    secondPreferences.slideshowRepeat = true;
    secondWindow.savePreferences(secondPreferences);
    bool ok = check(ketupaview::ui::ViewerSettingsStore(file)
                            .loadStartupState()
                            .preferences.alwaysOnTop &&
                        ketupaview::ui::ViewerSettingsStore(file)
                            .loadStartupState()
                            .preferences.slideshowRepeat,
                    "a preference save keeps another window's newer preference changes");

    secondWindow.saveOnClose(QByteArray("geometry"), directory.path(),
                             secondPreferences.rememberLastDirectory);
    ok &= check(ketupaview::ui::ViewerSettingsStore(file)
                    .loadStartupState()
                    .preferences.alwaysOnTop,
                "closing a window keeps another window's newer preference changes");
    return ok;
}

bool openDialogFilters()
{
    const QStringList withArchives = ketupaview::ui::imageOpenNameFilters(
        {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("png")}, {}, true);
    const QStringList withoutArchives =
        ketupaview::ui::imageOpenNameFilters({QStringLiteral("png")}, {}, false);
    bool ok = check(withArchives.size() == 3 &&
                        withArchives.at(0).contains(QStringLiteral("*.cbz")) &&
                        withArchives.at(0).contains(QStringLiteral("*.jpg *.png")) &&
                        withArchives.at(1) == QStringLiteral("Supported images (*.jpg *.png)"),
                    "open filters list all supported, images, then archives");
    ok &= check(withoutArchives.size() == 2 &&
                    !withoutArchives.at(0).contains(QStringLiteral("*.zip")),
                "open filters omit archives without the archive backend");
    // The image list carries the video suffixes too, as PageFormats::extensions does.
    const QStringList withVideos = ketupaview::ui::imageOpenNameFilters(
        {QStringLiteral("png"), QStringLiteral("mp4")},
        {QStringLiteral("webm"), QStringLiteral("mp4")}, true);
    ok &= check(withVideos.size() == 4 &&
                    withVideos.at(0).contains(QStringLiteral("*.mp4 *.png")) &&
                    withVideos.at(0).contains(QStringLiteral("*.webm")) &&
                    withVideos.at(1) == QStringLiteral("Supported images (*.png)") &&
                    withVideos.at(2) == QStringLiteral("Videos (*.mp4 *.webm)") &&
                    withVideos.at(3).contains(QStringLiteral("*.cbz")),
                "open filters add videos to all supported and their own group");
    // Use a native absolute path: QFileInfo::absolutePath() resolves Unix-rooted
    // paths differently on Windows, where a drive prefix is required.
    QTemporaryDir dialogDirectory;
    const QString currentFolder = dialogDirectory.filePath(QStringLiteral("images"));
    const QString currentImage = QDir(currentFolder).filePath(QStringLiteral("c.png"));
    const QString lastDirectory = dialogDirectory.filePath(QStringLiteral("last"));
    ok &= check(dialogDirectory.isValid() &&
                    ketupaview::ui::openDialogStartDirectory(currentImage, lastDirectory) ==
                        currentFolder &&
                    ketupaview::ui::openDialogStartDirectory({}, lastDirectory) ==
                        lastDirectory,
                "open dialogs start in the current folder, else the last directory");
    using ketupaview::FilePickerMode;
    using ketupaview::ui::usesBuiltInFilePicker;
    ok &= check(usesBuiltInFilePicker(FilePickerMode::Automatic, true) &&
                    !usesBuiltInFilePicker(FilePickerMode::Automatic, false),
                "Automatic follows the portal-based choice");
    ok &= check(usesBuiltInFilePicker(FilePickerMode::BuiltIn, false) &&
                    !usesBuiltInFilePicker(FilePickerMode::System, true),
                "an explicit file picker overrides the portal-based choice");
    return ok;
}

bool traceVocabulary()
{
    using ketupaview::ViewerCommand;
    bool ok = check(ketupaview::ui::viewerCommandTraceName(ViewerCommand::NextCollection) ==
                            QStringLiteral("next_collection") &&
                        ketupaview::ui::viewerCommandTraceName(ViewerCommand::ZoomIn) ==
                            QStringLiteral("viewer_action"),
                    "viewer commands keep their stable trace names");
    ok &= check(ketupaview::ui::viewerCommandTracesAfterDialog(ViewerCommand::OpenFolder) &&
                    !ketupaview::ui::viewerCommandTracesAfterDialog(ViewerCommand::NextPage) &&
                    ketupaview::ui::viewerCommandCompletesOwnTrace(ViewerCommand::NextPage) &&
                    ketupaview::ui::viewerCommandCompletesOwnTrace(
                        ViewerCommand::DeleteCurrentFile) &&
                    !ketupaview::ui::viewerCommandCompletesOwnTrace(ViewerCommand::ZoomIn),
                "trace ownership matches the commands that finish their own operation");
    ok &= check(ketupaview::ui::sourceFormatTraceCode(QStringLiteral("/x"), true, {QStringLiteral("png")}) == 0 &&
                    ketupaview::ui::sourceFormatTraceCode(QStringLiteral("a.cbr"), false, {QStringLiteral("png")}) == 7 &&
                    ketupaview::ui::sourceFormatTraceCode(QStringLiteral("a.png"), false, {QStringLiteral("png")}) == 4 &&
                    ketupaview::ui::sourceFormatTraceCode(QStringLiteral("a.txt"), false, {QStringLiteral("png")}) == 5,
                "opened-source trace codes distinguish folders, archives and images");
    return ok;
}

bool newInstanceArguments()
{
    return check(ketupaview::platform::newInstanceArguments(QStringLiteral("/b/v.cbz"),
                                                            QStringLiteral("01.png")) ==
                         QStringList({QStringLiteral("--archive-entry"),
                                      QStringLiteral("01.png"), QStringLiteral("/b/v.cbz")}) &&
                     ketupaview::platform::newInstanceArguments(QStringLiteral("/a.png"), {}) ==
                         QStringList({QStringLiteral("/a.png")}),
                 "new instances reopen the file and archive member");
}

bool viewerText()
{
    auto preferences = ketupaview::ViewerPreferences::defaults();
    preferences.showTooltips = true;
    preferences.moveWindowByDraggingImage = false;
    bool ok = check(ketupaview::ui::viewerWindowTitle(QStringLiteral("/b/v.cbz"),
                                                      QStringLiteral("x/01.png"), true) ==
                            QStringLiteral("01.png — v.cbz — KetupaView") &&
                        ketupaview::ui::viewerWindowTitle(QStringLiteral("/a.png"), {}, false) ==
                            QStringLiteral("KetupaView"),
                    "window titles name the member and archive only when information is shown");
    ok &= check(ketupaview::ui::canvasToolTip(preferences) ==
                    QStringLiteral("Use the mouse wheel to zoom; drag to pan"),
                "canvas tooltip follows the drag behavior");
    ok &= check(ketupaview::ui::imageOpenFailureMessage(QStringLiteral("boom"), true)
                    .contains(QStringLiteral("Increase the archive image limit")),
                "size-limit failures explain how to raise the limit");
    ok &= check(ketupaview::ui::collectionOpenedMessage(QStringLiteral("/lib/Vol 2"), {}, false) ==
                    QStringLiteral("Opened folder: Vol 2"),
                "collection toasts name the opened folder");
    ketupaview::ImageSequence sequence;
    sequence.setPages({{"/p/a.png", {}}, {"/p/b.png", {}}}, {"/p/b.png", {}});
    ok &= check(ketupaview::ui::pathAfterDeletion(false, sequence, std::nullopt, std::nullopt) ==
                        QStringLiteral("/p/a.png") &&
                    ketupaview::ui::pathAfterDeletion(true, sequence, std::nullopt,
                                                      QStringLiteral("/lib/prev.cbz")) ==
                        QStringLiteral("/lib/prev.cbz"),
                "deletion continues with a neighbor page or collection");
    return ok;
}

bool chromeStyles()
{
    auto preferences = ketupaview::ViewerPreferences::defaults();
    preferences.showWindowBorder = false;
    bool ok = check(ketupaview::ui::windowBorderStyle(preferences, true, Qt::black).width == 0 &&
                        ketupaview::ui::windowBorderStyle(preferences, true, Qt::black)
                            .styleSheet.isEmpty(),
                    "a disabled window border has no style and no margin");
    preferences.showWindowBorder = true;
    preferences.windowBorderWidth = 99;
    preferences.windowBorderColor = QStringLiteral("not-a-color");
    preferences.showBorderWhenUnfocused = false;
    preferences.blendBorderIntoWindowWhenUnfocused = true;
    const auto focused = ketupaview::ui::windowBorderStyle(preferences, true, Qt::black);
    const auto unfocused =
        ketupaview::ui::windowBorderStyle(preferences, false, QColor(QStringLiteral("#123456")));
    ok &= check(focused.width == 30 && focused.styleSheet.contains(QStringLiteral("#00ffff")) &&
                    unfocused.styleSheet.contains(QStringLiteral("#123456")),
                "border width is clamped, invalid colors fall back, unfocused borders blend");
    const auto sheets =
        ketupaview::ui::chromeStyleSheets(ketupaview::AppearanceMode::Dark, 50);
    ok &= check(sheets.titleBar.contains(QStringLiteral(", 128)")) &&
                    sheets.statusBar.startsWith(QStringLiteral("QStatusBar {")) &&
                    sheets.menuBar.startsWith(QStringLiteral("QMenuBar {")),
                "chrome style sheets apply the configured opacity");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    bool ok = settingsStoreRoundTrip();
    ok &= settingsStoreKeepsOtherInstanceChanges();
    ok &= openDialogFilters();
    ok &= traceVocabulary();
    ok &= newInstanceArguments();
    ok &= viewerText();
    ok &= chromeStyles();
    return ok ? 0 : 1;
}
