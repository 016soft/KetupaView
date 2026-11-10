// Tests for keyboard ownership between KetupaView and the embedded mpv
// player: Qt key -> mpv key names, canonical comparison of input.conf keys,
// and filtering input.conf against KetupaView's shortcuts.
#include "video/mpv_input_filter.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QGuiApplication>
#include <QKeySequence>

#include <iostream>

namespace {

using ketupaview::ui::canonicalMpvKey;
using ketupaview::ui::filterMpvInputConf;
using ketupaview::ui::mpvKeyName;
using ketupaview::ui::reservedMpvKeys;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool keyNames()
{
    bool ok = true;
    ok &= check(mpvKeyName(Qt::Key_R, Qt::NoModifier, QStringLiteral("r")) == u"r",
                "plain letter is lower-case");
    ok &= check(mpvKeyName(Qt::Key_R, Qt::ShiftModifier, QStringLiteral("R")) == u"R",
                "Shift is folded into the letter");
    ok &= check(mpvKeyName(Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier) == u"Ctrl+O",
                "Ctrl+Shift+letter keeps Ctrl and folds Shift");
    ok &= check(mpvKeyName(Qt::Key_Left, Qt::ControlModifier) == u"Ctrl+LEFT",
                "named key with modifier");
    ok &= check(mpvKeyName(Qt::Key_Left, Qt::ShiftModifier) == u"Shift+LEFT",
                "Shift stays on named keys");
    ok &= check(mpvKeyName(Qt::Key_Space, Qt::NoModifier, QStringLiteral(" ")) == u"SPACE",
                "space");
    ok &= check(mpvKeyName(Qt::Key_Escape, Qt::NoModifier) == u"ESC", "escape");
    ok &= check(mpvKeyName(Qt::Key_Delete, Qt::NoModifier) == u"DEL", "delete");
    ok &= check(mpvKeyName(Qt::Key_F11, Qt::NoModifier) == u"F11", "function key");
    ok &= check(mpvKeyName(Qt::Key_Plus, Qt::ShiftModifier, QStringLiteral("+")) == u"+",
                "shifted punctuation uses the typed character");
    ok &= check(mpvKeyName(Qt::Key_3, Qt::ShiftModifier, QStringLiteral("+")) == u"+",
                "layout character wins over the key code (Hungarian Shift+3)");
    ok &= check(mpvKeyName(Qt::Key_NumberSign, Qt::NoModifier, QStringLiteral("#")) ==
                    u"SHARP",
                "'#' is SHARP");
    ok &= check(mpvKeyName(Qt::Key_Plus, Qt::KeypadModifier, QStringLiteral("+")) ==
                    u"KP_ADD",
                "keypad plus");
    ok &= check(mpvKeyName(Qt::Key_5, Qt::KeypadModifier, QStringLiteral("5")) == u"KP5",
                "keypad digit");
    ok &= check(mpvKeyName(Qt::Key_Shift, Qt::ShiftModifier).isEmpty(),
                "lone modifier has no mpv name");
    ok &= check(mpvKeyName(Qt::Key_A, Qt::ControlModifier, QStringLiteral("\x01")) ==
                    u"Ctrl+a",
                "control characters in the text are ignored");
    return ok;
}

bool canonicalKeys()
{
    bool ok = true;
    ok &= check(canonicalMpvKey(QStringLiteral("shift+r")) == u"R", "shift+r == R");
    ok &= check(canonicalMpvKey(QStringLiteral("R")) == u"R", "R stays R");
    ok &= check(canonicalMpvKey(QStringLiteral("ctrl+shift+o")) == u"Ctrl+O",
                "modifiers are case-insensitive");
    ok &= check(canonicalMpvKey(QStringLiteral("Alt+Ctrl+x")) == u"Ctrl+Alt+x",
                "modifier order is canonical");
    ok &= check(canonicalMpvKey(QStringLiteral("left")) == u"LEFT", "named keys upper-case");
    ok &= check(canonicalMpvKey(QStringLiteral("Ctrl++")) == u"Ctrl++", "plus as the key");
    ok &= check(canonicalMpvKey(QStringLiteral("-")) == u"-", "minus as the key");
    ok &= check(canonicalMpvKey(QStringLiteral("sharp")) == u"SHARP", "SHARP");
    return ok;
}

QSet<QString> defaultReservedKeys()
{
    const auto preferences = ketupaview::ViewerPreferences::defaults();
    QList<QKeySequence> shortcuts;
    for (const QString &shortcut : preferences.keyboardShortcuts) {
        shortcuts.append(QKeySequence(shortcut, QKeySequence::PortableText));
    }
    return reservedMpvKeys(shortcuts);
}

bool reservedDefaults()
{
    const QSet<QString> reserved = defaultReservedKeys();
    bool ok = true;
    for (const char *key : {"LEFT", "RIGHT", "Ctrl+LEFT", "Ctrl+RIGHT", "f", "w", "1", "r",
                            "R", "h", "v", "i", "DEL", "ESC", "F11", "Ctrl+o", "Ctrl+O", "+",
                            "-", "Ctrl+0", "Ctrl+9"}) {
        ok &= check(reserved.contains(QString::fromLatin1(key)),
                    qPrintable(QStringLiteral("default shortcut %1 is reserved")
                                   .arg(QString::fromLatin1(key))));
    }
    for (const char *key : {"SPACE", "m", "UP", "DOWN", "q", "s"}) {
        ok &= check(!reserved.contains(QString::fromLatin1(key)),
                    qPrintable(QStringLiteral("%1 stays with mpv")
                                   .arg(QString::fromLatin1(key))));
    }
    return ok;
}

bool inputConfFiltering()
{
    const QString input = QStringLiteral(
        "# My mpv bindings\n"
        "RIGHT seek 5\n"
        "SPACE cycle pause\n"
        "shift+r cycle_values video-rotate 90 180 270 0\n"
        "{default} f cycle fullscreen\n"
        "  Ctrl+LEFT no-osd sub-seek -1\n"
        "f-g show-text sequence\n"
        "g-f show-text other\n"
        "m cycle mute   # keep\n"
        "\n");
    const auto result = filterMpvInputConf(input, defaultReservedKeys());
    bool ok = true;
    ok &= check(result.removedKeys ==
                    QStringList({QStringLiteral("RIGHT"), QStringLiteral("shift+r"),
                                 QStringLiteral("f"), QStringLiteral("Ctrl+LEFT"),
                                 QStringLiteral("f-g")}),
                "only KetupaView-owned keys are removed");
    ok &= check(result.content.contains(u"# [KetupaView shortcut] RIGHT seek 5"),
                "removed bindings stay visible as comments");
    ok &= check(result.content.contains(u"\nSPACE cycle pause\n"), "SPACE binding kept");
    ok &= check(result.content.contains(u"\ng-f show-text other\n"),
                "sequence starting with a free key kept");
    ok &= check(result.content.contains(u"\nm cycle mute   # keep\n"), "m binding kept");
    ok &= check(result.content.startsWith(u"# My mpv bindings\n"), "comments kept");
    ok &= check(result.content.count(QLatin1Char('\n')) == input.count(QLatin1Char('\n')),
                "line count unchanged");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication application(argc, argv);
    bool ok = keyNames();
    ok &= canonicalKeys();
    ok &= reservedDefaults();
    ok &= inputConfFiltering();
    return ok ? 0 : 1;
}
