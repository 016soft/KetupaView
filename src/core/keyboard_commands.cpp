#include <ketupaview/core/keyboard_commands.h>

#include <QCoreApplication>

#include <array>

namespace ketupaview {
namespace {

struct KeyboardCommand final {
    const char *id;
    const char *defaultShortcut;
    // Source text in the "ViewerPreferences" context; null for slideshow
    // intervals, which use a plural form instead.
    const char *name;
    int slideshowSeconds;
};

// Preferences row order. Slideshow interval N maps to an N-second interval.
constexpr std::array<KeyboardCommand, 33> KeyboardCommands{{
    {"openImageAction", "Ctrl+O", QT_TRANSLATE_NOOP("ViewerPreferences", "Open image"), 0},
    {"openFolderAction", "Ctrl+Shift+O", QT_TRANSLATE_NOOP("ViewerPreferences", "Open folder"), 0},
    {"openNewInstanceAction", "",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Open as new instance"), 0},
    {"closeCurrentSourceAction", "", QT_TRANSLATE_NOOP("ViewerPreferences", "Close"), 0},
    {"deleteCurrentFileAction", "Delete",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Delete current file"), 0},
    {"preferencesAction", "Ctrl+Comma", QT_TRANSLATE_NOOP("ViewerPreferences", "Preferences"), 0},
    {"showExifInformationAction", "I",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Show EXIF information"), 0},
    {"previousPageAction", "Left",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Previous image/page"), 0},
    {"nextPageAction", "Right", QT_TRANSLATE_NOOP("ViewerPreferences", "Next image/page"), 0},
    {"previousCollectionAction", "Ctrl+Left",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Previous folder/archive"), 0},
    {"nextCollectionAction", "Ctrl+Right",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Next folder/archive"), 0},
    {"showThumbnailsAction", "T", QT_TRANSLATE_NOOP("ViewerPreferences", "Thumbnails"), 0},
    {"fitWindowAction", "F", QT_TRANSLATE_NOOP("ViewerPreferences", "Fit to window"), 0},
    {"fitWidthAction", "W", QT_TRANSLATE_NOOP("ViewerPreferences", "Fit to width"), 0},
    {"actualSizeAction", "1", QT_TRANSLATE_NOOP("ViewerPreferences", "Actual size"), 0},
    {"zoomInAction", "+", QT_TRANSLATE_NOOP("ViewerPreferences", "Zoom in"), 0},
    {"zoomOutAction", "-", QT_TRANSLATE_NOOP("ViewerPreferences", "Zoom out"), 0},
    {"rotateClockwiseAction", "R", QT_TRANSLATE_NOOP("ViewerPreferences", "Rotate clockwise"), 0},
    {"rotateCounterClockwiseAction", "Shift+R",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Rotate counter-clockwise"), 0},
    {"flipHorizontalAction", "H", QT_TRANSLATE_NOOP("ViewerPreferences", "Flip horizontally"), 0},
    {"flipVerticalAction", "V", QT_TRANSLATE_NOOP("ViewerPreferences", "Flip vertically"), 0},
    {"toggleFullscreenAction", "F11",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Toggle fullscreen"), 0},
    {"leaveFullscreenAction", "Esc",
     QT_TRANSLATE_NOOP("ViewerPreferences", "Escape / close action"), 0},
    {"slideshowStopAction", "Ctrl+0", QT_TRANSLATE_NOOP("ViewerPreferences", "Stop slideshow"), 0},
    {"slideshowInterval1Action", "Ctrl+1", nullptr, 1},
    {"slideshowInterval2Action", "Ctrl+2", nullptr, 2},
    {"slideshowInterval3Action", "Ctrl+3", nullptr, 3},
    {"slideshowInterval4Action", "Ctrl+4", nullptr, 4},
    {"slideshowInterval5Action", "Ctrl+5", nullptr, 5},
    {"slideshowInterval6Action", "Ctrl+6", nullptr, 6},
    {"slideshowInterval7Action", "Ctrl+7", nullptr, 7},
    {"slideshowInterval8Action", "Ctrl+8", nullptr, 8},
    {"slideshowInterval9Action", "Ctrl+9", nullptr, 9},
}};

const KeyboardCommand *findCommand(const QString &commandId)
{
    for (const KeyboardCommand &command : KeyboardCommands) {
        if (commandId == QLatin1StringView(command.id)) {
            return &command;
        }
    }
    return nullptr;
}

} // namespace

const QStringList &keyboardCommandIds()
{
    static const QStringList ids = [] {
        QStringList result;
        result.reserve(static_cast<qsizetype>(KeyboardCommands.size()));
        for (const KeyboardCommand &command : KeyboardCommands) {
            result.append(QString::fromLatin1(command.id));
        }
        return result;
    }();
    return ids;
}

QString defaultKeyboardShortcut(const QString &commandId)
{
    const KeyboardCommand *command = findCommand(commandId);
    return command != nullptr ? QString::fromLatin1(command->defaultShortcut) : QString();
}

QString commandName(const QString &commandId)
{
    const KeyboardCommand *command = findCommand(commandId);
    if (command == nullptr) {
        return commandId;
    }
    if (command->slideshowSeconds > 0) {
        return QCoreApplication::translate("ViewerPreferences", "Slideshow: %n second(s)",
                                           nullptr, command->slideshowSeconds);
    }
    return QCoreApplication::translate("ViewerPreferences", command->name);
}

} // namespace ketupaview
