#include "mpv_input_filter.h"

#include <QHash>
#include <QRegularExpression>

#include <array>

namespace ketupaview::ui {
namespace {

struct ModifierName final {
    Qt::KeyboardModifier modifier;
    QLatin1StringView name;
};

// mpv's canonical modifier order.
constexpr std::array<ModifierName, 4> ModifierNames{{
    {Qt::ShiftModifier, QLatin1StringView("Shift")},
    {Qt::ControlModifier, QLatin1StringView("Ctrl")},
    {Qt::AltModifier, QLatin1StringView("Alt")},
    {Qt::MetaModifier, QLatin1StringView("Meta")},
}};

const QHash<int, QString> &namedKeys()
{
    static const QHash<int, QString> keys{
        {Qt::Key_Left, QStringLiteral("LEFT")},
        {Qt::Key_Right, QStringLiteral("RIGHT")},
        {Qt::Key_Up, QStringLiteral("UP")},
        {Qt::Key_Down, QStringLiteral("DOWN")},
        {Qt::Key_Space, QStringLiteral("SPACE")},
        {Qt::Key_Return, QStringLiteral("ENTER")},
        {Qt::Key_Enter, QStringLiteral("KP_ENTER")},
        {Qt::Key_Escape, QStringLiteral("ESC")},
        {Qt::Key_Backspace, QStringLiteral("BS")},
        {Qt::Key_Tab, QStringLiteral("TAB")},
        {Qt::Key_Backtab, QStringLiteral("TAB")},
        {Qt::Key_Insert, QStringLiteral("INS")},
        {Qt::Key_Delete, QStringLiteral("DEL")},
        {Qt::Key_Home, QStringLiteral("HOME")},
        {Qt::Key_End, QStringLiteral("END")},
        {Qt::Key_PageUp, QStringLiteral("PGUP")},
        {Qt::Key_PageDown, QStringLiteral("PGDWN")},
        {Qt::Key_Print, QStringLiteral("PRINT")},
        {Qt::Key_Pause, QStringLiteral("PAUSE")},
        {Qt::Key_Menu, QStringLiteral("MENU")},
        {Qt::Key_MediaPlay, QStringLiteral("PLAY")},
        {Qt::Key_MediaPause, QStringLiteral("PAUSE")},
        {Qt::Key_MediaTogglePlayPause, QStringLiteral("PLAYPAUSE")},
        {Qt::Key_MediaStop, QStringLiteral("STOP")},
        {Qt::Key_MediaNext, QStringLiteral("NEXT")},
        {Qt::Key_MediaPrevious, QStringLiteral("PREV")},
        {Qt::Key_Forward, QStringLiteral("FORWARD")},
        {Qt::Key_Back, QStringLiteral("REWIND")},
        {Qt::Key_VolumeUp, QStringLiteral("VOLUME_UP")},
        {Qt::Key_VolumeDown, QStringLiteral("VOLUME_DOWN")},
        {Qt::Key_VolumeMute, QStringLiteral("MUTE")},
    };
    return keys;
}

QString keypadKeyName(int qtKey)
{
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        return QStringLiteral("KP%1").arg(qtKey - Qt::Key_0);
    }
    switch (qtKey) {
    case Qt::Key_Period:
    case Qt::Key_Comma: return QStringLiteral("KP_DEC");
    case Qt::Key_Enter:
    case Qt::Key_Return: return QStringLiteral("KP_ENTER");
    case Qt::Key_Plus: return QStringLiteral("KP_ADD");
    case Qt::Key_Minus: return QStringLiteral("KP_SUBTRACT");
    case Qt::Key_Asterisk: return QStringLiteral("KP_MULTIPLY");
    case Qt::Key_Slash: return QStringLiteral("KP_DIVIDE");
    default: return {};
    }
}

bool isModifierOnlyKey(int qtKey)
{
    switch (qtKey) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_Hyper_L:
    case Qt::Key_Hyper_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
    case Qt::Key_unknown:
        return true;
    default:
        return false;
    }
}

// '#' starts an input.conf comment, so mpv spells it SHARP.
QString characterKeyName(QChar character)
{
    return character == QLatin1Char('#') ? QStringLiteral("SHARP") : QString(character);
}

QString composeKeyName(Qt::KeyboardModifiers modifiers, const QString &key)
{
    QString name;
    for (const ModifierName &modifier : ModifierNames) {
        if (modifiers.testFlag(modifier.modifier)) {
            name += modifier.name;
            name += QLatin1Char('+');
        }
    }
    return name + key;
}

// Splits "Ctrl+a-b" style key sequences: '-' separates keys unless it is the
// key itself ("-", "Ctrl+-") or the start of a name.
QString firstKeyOfSequence(const QString &token)
{
    for (qsizetype index = 1; index + 1 < token.size(); ++index) {
        if (token.at(index) == QLatin1Char('-') && token.at(index - 1) != QLatin1Char('+')) {
            return token.left(index);
        }
    }
    return token;
}

} // namespace

QString mpvKeyName(int qtKey, Qt::KeyboardModifiers modifiers, const QString &text)
{
    if (isModifierOnlyKey(qtKey)) {
        return {};
    }
    Qt::KeyboardModifiers prefix = modifiers & (Qt::ShiftModifier | Qt::ControlModifier |
                                                Qt::AltModifier | Qt::MetaModifier);
    if (modifiers.testFlag(Qt::KeypadModifier)) {
        const QString keypad = keypadKeyName(qtKey);
        if (!keypad.isEmpty()) {
            return composeKeyName(prefix, keypad);
        }
    }
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        // Shift is part of the letter, as mpv writes it ("R", not "Shift+r").
        const QChar letter(static_cast<char16_t>(u'a' + (qtKey - Qt::Key_A)));
        const bool shifted = prefix.testFlag(Qt::ShiftModifier);
        prefix.setFlag(Qt::ShiftModifier, false);
        return composeKeyName(prefix, shifted ? letter.toUpper() : letter);
    }
    if (const auto named = namedKeys().constFind(qtKey); named != namedKeys().cend()) {
        return composeKeyName(prefix, named.value());
    }
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F35) {
        return composeKeyName(prefix, QStringLiteral("F%1").arg(qtKey - Qt::Key_F1 + 1));
    }
    // The layout's character for punctuation and non-Latin keys already
    // includes Shift; Ctrl/Alt combinations may report control characters.
    if (text.size() == 1 && text.at(0).isPrint() && !text.at(0).isSpace()) {
        prefix.setFlag(Qt::ShiftModifier, false);
        return composeKeyName(prefix, characterKeyName(text.at(0)));
    }
    if (qtKey > Qt::Key_Space && qtKey <= Qt::Key_AsciiTilde) {
        return composeKeyName(prefix, characterKeyName(QChar(static_cast<char16_t>(qtKey))));
    }
    return {};
}

QString canonicalMpvKey(const QString &mpvKey)
{
    QString remainder = mpvKey.trimmed();
    Qt::KeyboardModifiers modifiers;
    bool strippedModifier = true;
    while (strippedModifier) {
        strippedModifier = false;
        for (const ModifierName &modifier : ModifierNames) {
            const qsizetype prefixLength = modifier.name.size() + 1;
            if (remainder.size() > prefixLength &&
                remainder.startsWith(modifier.name, Qt::CaseInsensitive) &&
                remainder.at(modifier.name.size()) == QLatin1Char('+')) {
                modifiers |= modifier.modifier;
                remainder.remove(0, prefixLength);
                strippedModifier = true;
            }
        }
    }
    if (remainder.isEmpty()) {
        return {};
    }
    if (remainder.size() == 1) {
        QChar character = remainder.at(0);
        if (character.isLetter()) {
            if (modifiers.testFlag(Qt::ShiftModifier)) {
                character = character.toUpper();
                modifiers.setFlag(Qt::ShiftModifier, false);
            }
            return composeKeyName(modifiers, QString(character));
        }
        return composeKeyName(modifiers, characterKeyName(character));
    }
    return composeKeyName(modifiers, remainder.toUpper());
}

QSet<QString> reservedMpvKeys(const QList<QKeySequence> &shortcuts)
{
    QSet<QString> reserved;
    for (const QKeySequence &shortcut : shortcuts) {
        if (shortcut.count() != 1) {
            continue;
        }
        const QKeyCombination chord = shortcut[0];
        const QString name = mpvKeyName(chord.key(), chord.keyboardModifiers());
        if (!name.isEmpty()) {
            reserved.insert(canonicalMpvKey(name));
        }
    }
    return reserved;
}

MpvInputConfFilterResult filterMpvInputConf(const QString &content,
                                            const QSet<QString> &reservedKeys)
{
    // Optional "{section}" prefix, then the key (or key sequence) token.
    static const QRegularExpression binding(QStringLiteral(R"(^\s*(?:\{[^}]*\}\s+)?(\S+))"));
    MpvInputConfFilterResult result;
    QStringList lines = content.split(QLatin1Char('\n'));
    for (QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QRegularExpressionMatch match = binding.match(line);
        if (!match.hasMatch()) {
            continue;
        }
        const QString keyToken = match.captured(1);
        if (reservedKeys.contains(canonicalMpvKey(firstKeyOfSequence(keyToken)))) {
            result.removedKeys.append(keyToken);
            line.prepend(QStringLiteral("# [KetupaView shortcut] "));
        }
    }
    result.content = lines.join(QLatin1Char('\n'));
    return result;
}

} // namespace ketupaview::ui
