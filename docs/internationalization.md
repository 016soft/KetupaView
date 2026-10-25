# Internationalization

KetupaView uses Qt Linguist with English source text, Qt `tr()`/`QCoreApplication::translate()`,
`.ts` catalogs, and compiled `.qm` resources. The supported interface languages are
Hungarian (`hu`), Japanese (`ja`), German (`de`), and Italian (`it`), in addition to English.
The catalog sources live in `translations/`; compiled catalogs are embedded in the application
under `:/i18n/` and are not shipped as sidecar files.

The translation wording has not had independent native-speaker review. Arrange
that review before treating translated copy as final public-release text.

## Using the language selector

Open **Preferences → General → Language** and choose **System default**, **English**,
**Magyar**, **日本語**, **Deutsch**, or **Italiano**. System default follows the first supported
language in the operating system's UI-language preference list, including regional variants,
and uses English if none match. The preference is stored as a stable code in
`general/language` (`system`, `en`, `hu`, `ja`, `de`, or `it`), never as the displayed name.

The application switches languages after **OK**, without a restart. **Cancel** discards the
selection. **Restore defaults** selects System default in the dialog and applies it only if the
dialog is accepted.

## Updating existing translations

Configure a normal Qt 6.12+ build with the Qt **LinguistTools/Qt Tools** and **Translations**
components installed, then update the catalogs:

```sh
cmake --build build/ide/linux-debug --target update_translations
```

```powershell
cmake --build build/ide/windows-debug --target update_translations
```

Open the desired `translations/ketupaview_<language>.ts` in Qt Linguist, fill new and changed
messages, and save it. The English catalog is intentionally plural-only; Qt's update target
regenerates it from source plural messages. To compile catalogs without building the app:

```sh
cmake --build build/ide/linux-debug --target release_translations
```

Normal application builds compile and embed all five catalogs. `.qm` files are generated
artifacts and are ignored by Git. Run `python scripts/check-translations.py translations` to
check catalog coverage, completion, placeholder preservation, and plural-form counts.

For message extraction, use a literal recognized by `lupdate`: `tr("...")` in a class with
`Q_OBJECT`, or an explicit stable context such as
`QCoreApplication::translate("ArchiveErrors", "...")`. Do not hide source strings behind a
runtime helper taking `const char *`; `lupdate` cannot reliably extract those. Use complete
sentences and preserve `%1`, `%2`, `%n`, newlines, and menu mnemonic `&` markers. Use numerus
messages for counts, for example `tr("%n second(s)", nullptr, count)`, with English singular
and plural forms in `ketupaview_en.ts`.

Translate only text shown to people. Keep settings keys and language codes, action IDs, object
names, shortcuts, file paths, archive member names, file extensions, trace fields, and other
machine-facing values stable and untranslated. Keep technical formats and units meaningful.

New Preferences controls and their status/error explanations must use Qt `tr()`
or `QCoreApplication::translate()` in a stable context. Update all five
`ketupaview_<language>.ts` catalogs with `update_translations`, then compile and
run the catalog checker; machine-facing MIME names, extensions, XDG paths, and
registry identifiers are not translated.

For maintained OS-integration and archive UI/error wording, run
`python scripts/apply-os-integration-translations.py` after `update_translations`
and before the catalog checker. The helper updates only its listed context/source
messages; it does not replace normal Qt extraction or review of unrelated text.

## Adding a language

1. Confirm the Qt 6.12 Qt Translations component provides Qt base catalogs for the language.
2. Add its lowercase language code to `I18N_TRANSLATED_LANGUAGES` in `CMakeLists.txt` and
   add a catalog at `translations/ketupaview_<code>.ts` using `update_translations`.
3. Add the code to `ApplicationLanguageManager::normalizedLanguage()` and
   `systemLanguage()`, and add its native self-name and stable code to the General language
   selector in `PreferencesDialog`.
4. Translate every extracted application message, preserve all placeholders, and provide the
   number of plural forms Qt expects for that locale. Keep English's catalog plural-only.
5. Extend `scripts/check-translations.py` with the locale's expected plural-form count, update
   the language/resource and UI-switch tests, and add the Qt `qttranslations` component to the
   GitHub Actions Qt archive list as needed.
6. Run `update_translations`, `python scripts/check-translations.py translations`,
   `release_translations`, the i18n/preferences tests, and the existing application tests.
   Review menus, Preferences, dialogs, and CJK/diacritic rendering in a native desktop session.

Qt's standard-widget translations are merged from `qtbase` into KetupaView's catalogs by
`MERGE_QT_TRANSLATIONS`. This is why Windows deployment uses `windeployqt --no-translations`:
the required Qt and KetupaView strings are already in the executable's embedded resources.
The Linux application uses the same embedded catalogs. If Qt's language catalogs are missing
from the SDK, CMake reports that limitation rather than silently claiming native Qt dialog
translation coverage.
