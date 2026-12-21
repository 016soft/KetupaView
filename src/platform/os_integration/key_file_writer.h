#pragma once

#include "../../i18n/system_text.h"

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

// Writes a key file in the Desktop Entry / GLib GKeyFile format, as Dolphin
// service menus, Nemo actions and desktop entries use it:
//
//     KeyFileWriter file;
//     file.group(u"Desktop Entry");
//     file.set(u"Type", u"Application");
//     file.setList(u"MimeType", mimeTypes);       // "a;b;" with ';' escaped
//     file.setLocalized(u"Name", u"View", translations);
//     QString text = file.text();
//
// Lines come out in the order they are added. Every value is escaped here, the
// way g_key_file_set_string writes it, so a caller only builds the value
// itself: \\, \n, \t, \r, and leading and trailing spaces as \s (GLib keeps a
// trailing space raw, but KDE's KConfig trims it). List items also escape ';'.
// Command-line quoting inside Exec is a separate step that the caller does
// first (desktopExecQuote, shellQuote).
//
// Group names, keys and locales are checked against the Desktop Entry
// specification. A misuse (a key before any group, a repeated key or group,
// an invalid name, a NUL character) drops that line, keeps the first error
// and logs it; text() still returns the valid lines, and error() tells tests
// what went wrong.

namespace ketupaview::platform::linux_detail {

class KeyFileWriter final {
public:
    // Starts a `[name]` group; groups after the first are preceded by an
    // empty line.
    void group(QStringView name);

    // `key=value`
    void set(QStringView key, QStringView value);

    // `key=item;item;` (the trailing ';' the specification recommends).
    void setList(QStringView key, const QStringList &items);

    // `key=value`, then `key[language]=text` for each translation, in the
    // given order.
    void setLocalized(QStringView key, QStringView value,
                      const QList<ketupaview::i18n::LocalizedText> &translations);

    [[nodiscard]] QString text() const { return text_; }
    [[nodiscard]] QByteArray toUtf8() const { return text_.toUtf8(); }
    [[nodiscard]] bool isValid() const { return error_.isEmpty(); }
    [[nodiscard]] QString error() const { return error_; }

    // The escaped form of a string value, and of one list item.
    [[nodiscard]] static QString escapeValue(QStringView value);
    [[nodiscard]] static QString escapeListItem(QStringView item);

private:
    bool startEntry(QStringView key, QStringView locale, QStringView value);
    void fail(const QString &message);

    QString text_;
    QString error_;
    QSet<QString> groups_;
    QSet<QString> keysInGroup_;
    bool inGroup_ = false;
};

} // namespace ketupaview::platform::linux_detail
