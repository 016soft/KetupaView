#pragma once

#include <QList>
#include <QString>

namespace ketupaview::i18n {

// Translations of KetupaView's text for the operating system rather than for
// its own windows: desktop entries, file manager menus and Windows registry
// entries. The OS shows them in the system language, whatever language
// KetupaView itself uses, so they are looked up in the embedded catalogs
// directly instead of through the installed translator. Mark the source text
// with QT_TRANSLATE_NOOP so lupdate extracts it. Without the catalogs (in a
// test that does not embed them) the English source text is returned.

// `sourceText` translated into `language` ("en" or a missing catalog gives the
// source text).
[[nodiscard]] QString translateFor(const QString &language, const char *context,
                                   const char *sourceText);

// The supported language the system UI uses (English when none matches).
[[nodiscard]] QString systemUiLanguage();

// `sourceText` in the system UI language: for single-valued OS text such as a
// Windows registry description or a Nautilus script name.
[[nodiscard]] QString translateForSystem(const char *context, const char *sourceText);

struct LocalizedText final {
    QString language;
    QString text;
};

// `sourceText` in every translated language whose catalog has it, for formats
// that carry all of them (desktop entry Name[de]= keys).
[[nodiscard]] QList<LocalizedText> translationsOf(const char *context, const char *sourceText);

} // namespace ketupaview::i18n
