#include "key_file_writer.h"

#include <QDebug>
#include <QRegularExpression>

namespace ketupaview::platform::linux_detail {
namespace {

// Desktop Entry specification: keys are A-Za-z0-9-; a locale is
// lang_COUNTRY.ENCODING@MODIFIER with everything after lang optional.
bool isValidKey(QStringView key)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9-]+$"));
    return pattern.matchView(key).hasMatch();
}

bool isValidLocale(QStringView locale)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z]{2,3}(_[A-Za-z]{2})?(\\.[A-Za-z0-9-]+)?(@[A-Za-z0-9]+)?$"));
    return pattern.matchView(locale).hasMatch();
}

// Printable ASCII except '[' and ']'.
bool isValidGroupName(QStringView name)
{
    if (name.isEmpty()) {
        return false;
    }
    for (const QChar character : name) {
        const char16_t code = character.unicode();
        if (code < 0x20 || code > 0x7e || code == u'[' || code == u']') {
            return false;
        }
    }
    return true;
}

QString escape(QStringView value, bool listItem)
{
    // Leading and trailing spaces would be trimmed by readers.
    qsizetype first = 0;
    while (first < value.size() && value.at(first) == QLatin1Char(' ')) {
        ++first;
    }
    qsizetype end = value.size();
    while (end > first && value.at(end - 1) == QLatin1Char(' ')) {
        --end;
    }
    QString result;
    result.reserve(value.size() + 8);
    for (qsizetype index = 0; index < value.size(); ++index) {
        const QChar character = value.at(index);
        switch (character.unicode()) {
        case u'\\': result += QStringLiteral("\\\\"); break;
        case u'\n': result += QStringLiteral("\\n"); break;
        case u'\t': result += QStringLiteral("\\t"); break;
        case u'\r': result += QStringLiteral("\\r"); break;
        case u' ':
            result += index < first || index >= end ? QStringLiteral("\\s") : QStringLiteral(" ");
            break;
        case u';':
            result += listItem ? QStringLiteral("\\;") : QStringLiteral(";");
            break;
        default: result += character; break;
        }
    }
    return result;
}

} // namespace

QString KeyFileWriter::escapeValue(QStringView value)
{
    return escape(value, false);
}

QString KeyFileWriter::escapeListItem(QStringView item)
{
    return escape(item, true);
}

void KeyFileWriter::group(QStringView name)
{
    const QString groupName = name.toString();
    // After a refused group, its keys are refused too, so they never land in
    // the group before it.
    if (!isValidGroupName(name)) {
        inGroup_ = false;
        fail(QStringLiteral("invalid group name \"%1\"").arg(groupName));
        return;
    }
    if (groups_.contains(groupName)) {
        inGroup_ = false;
        fail(QStringLiteral("group [%1] written twice").arg(groupName));
        return;
    }
    if (!groups_.isEmpty()) {
        text_ += QLatin1Char('\n');
    }
    groups_.insert(groupName);
    keysInGroup_.clear();
    inGroup_ = true;
    text_ += QLatin1Char('[') + groupName + QStringLiteral("]\n");
}

void KeyFileWriter::set(QStringView key, QStringView value)
{
    if (startEntry(key, {}, value)) {
        text_ += escapeValue(value) + QLatin1Char('\n');
    }
}

void KeyFileWriter::setList(QStringView key, const QStringList &items)
{
    QString line;
    for (const QString &item : items) {
        line += escapeListItem(item) + QLatin1Char(';');
    }
    if (startEntry(key, {}, items.join(QString()))) {
        text_ += line + QLatin1Char('\n');
    }
}

void KeyFileWriter::setLocalized(QStringView key, QStringView value,
                                 const QList<ketupaview::i18n::LocalizedText> &translations)
{
    if (!startEntry(key, {}, value)) {
        return;
    }
    text_ += escapeValue(value) + QLatin1Char('\n');
    for (const auto &translation : translations) {
        if (startEntry(key, translation.language, translation.text)) {
            text_ += escapeValue(translation.text) + QLatin1Char('\n');
        }
    }
}

// Checks the entry and writes its `key=` or `key[locale]=` part.
bool KeyFileWriter::startEntry(QStringView key, QStringView locale, QStringView value)
{
    const QString name = locale.isEmpty()
        ? key.toString()
        : key.toString() + QLatin1Char('[') + locale.toString() + QLatin1Char(']');
    if (!inGroup_) {
        fail(QStringLiteral("key %1 written before any group").arg(name));
        return false;
    }
    if (!isValidKey(key) || (!locale.isEmpty() && !isValidLocale(locale))) {
        fail(QStringLiteral("invalid key \"%1\"").arg(name));
        return false;
    }
    if (keysInGroup_.contains(name)) {
        fail(QStringLiteral("key %1 written twice in one group").arg(name));
        return false;
    }
    // A list is checked as its joined items, which keeps their NULs.
    if (value.contains(QChar())) {
        fail(QStringLiteral("key %1 has a NUL character").arg(name));
        return false;
    }
    keysInGroup_.insert(name);
    text_ += name + QLatin1Char('=');
    return true;
}

void KeyFileWriter::fail(const QString &message)
{
    qWarning().noquote() << "Key file writer:" << message;
    if (error_.isEmpty()) {
        error_ = message;
    }
}

} // namespace ketupaview::platform::linux_detail
