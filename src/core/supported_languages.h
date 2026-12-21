#pragma once

#include <QStringView>

#include <array>

namespace ketupaview {

// Single source of truth for the UI languages KetupaView ships. Settings
// validation, the language manager and the Preferences language list all read
// this table. It must match English plus I18N_TRANSLATED_LANGUAGES in
// CMakeLists.txt; ketupaview_i18n_tests checks both directions.
struct SupportedLanguage final {
    QStringView code;
    // Shown untranslated in Preferences so users can find their own language;
    // English is the exception and is translated there.
    QStringView nativeName;
};

inline constexpr QStringView SystemLanguageCode = u"system";
inline constexpr QStringView SourceLanguageCode = u"en";

inline constexpr std::array<SupportedLanguage, 5> SupportedLanguages{{
    {u"en", u"English"},
    {u"hu", u"Magyar"},
    {u"ja", u"日本語"},
    {u"de", u"Deutsch"},
    {u"it", u"Italiano"},
}};

// Exact, case-sensitive match against a shipped language code ("system" is
// not a language code).
[[nodiscard]] constexpr bool isSupportedLanguage(QStringView code) noexcept
{
    for (const SupportedLanguage &language : SupportedLanguages) {
        if (language.code == code) {
            return true;
        }
    }
    return false;
}

} // namespace ketupaview
