# Translations

For developers: how KetupaView's interface is translated, how to update the
catalogs, what must stay untranslated, and how to add a language.

KetupaView uses Qt Linguist with English source text, Qt `tr()`/`QCoreApplication::translate()`,
`.ts` catalogs, and compiled `.qm` resources. The supported interface languages are
Hungarian (`hu`), Japanese (`ja`), German (`de`), and Italian (`it`), in addition to English.
The catalog sources live in `translations/`; compiled catalogs are embedded in the application
under `:/i18n/` and are not shipped as sidecar files.

The translation wording has not had independent native-speaker review. Arrange
that review before treating translated copy as final public-release text.

## Language setting

Users choose the language in **Preferences → General → Language**; see
[interface language](../user/features.md#interface-language). It is stored as
a stable code in `General/language` (`system`, `en`, `hu`, `ja`, `de`, or
`it`), never as the displayed name.

## Updating existing translations

Configure a normal Qt 6.11+ build with the Qt **LinguistTools/Qt Tools** and **Translations**
components installed, then update the catalogs (use your own build directory; these
are the IDE preset directories):

```sh
cmake --build build/ide/linux-system-debug --target update_translations
```

```powershell
cmake --build build/ide/windows-debug --target update_translations
```

Open the desired `translations/ketupaview_<language>.ts` in Qt Linguist, fill new and changed
messages, and save it. The English catalog is intentionally plural-only; Qt's update target
regenerates it from source plural messages. To compile catalogs without building the app:

```sh
cmake --build build/ide/linux-system-debug --target release_translations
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

`lupdate` reads the sources of the targets named in `qt_add_translations` and
the extra `SOURCES` listed there. A file whose strings live outside those
targets — the optional video module, the archive backend this build does not
compile, or a header no target lists — must be added to that `SOURCES` list,
or its strings are dropped from the catalogs.

### What is translated

- **Shown in KetupaView's windows:** every string, in the application language.
  Numbers, file sizes and dates are not tied to it: they use the system's
  regional formats (`QLocale::system()`), as the user set them in the OS.
- **Logs and diagnostics:** stay English, for anyone reading a shared log.
  This covers `qCDebug`/`qCWarning` output, `KetupaView.log`, performance
  reports and stderr.
- **Third-party library messages** (libarchive, libzip) are English and may
  name archive entries. They are not shown: archive errors show KetupaView's
  translated message, with a translated reason mapped from the library's
  error number (`src/archive/archive_errors.cpp`), and only the numbers are
  logged.
- **Text the operating system shows** (desktop entries, file manager menus,
  Windows registry descriptions) follows the system language, not
  KetupaView's, because other applications show it. Formats that carry every
  language get all of them (`Name[de]=` keys in desktop entries); single-valued
  places (a Windows verb or file type name, a Nautilus script file name) use
  the system UI language at the time they are written. `src/i18n/system_text.h`
  looks the text up in the embedded catalogs; mark such source text with
  `QT_TRANSLATE_NOOP("OsIntegration", "...")` so `lupdate` extracts it. The
  installer's file type name is an Inno Setup `[CustomMessages]` entry, and
  the desktop entry template `packaging/linux/ketupaview.desktop.in` carries
  its `Comment[<language>]=` lines directly; keep both in step with the
  catalogs.

For maintained OS-integration and archive UI/error wording, run
`python scripts/apply-os-integration-translations.py` after `update_translations`
and before the catalog checker. The helper updates only its listed context/source
messages; it does not replace normal Qt extraction or review of unrelated text.

## Adding a language

1. Confirm Qt ships base catalogs for the language: `qt_<code>.qm` in Qt's `translations`
   directory (the Qt Translations component, part of the default Qt install).
2. Add its lowercase language code to `I18N_TRANSLATED_LANGUAGES` in `CMakeLists.txt` and
   add a catalog at `translations/ketupaview_<code>.ts` using `update_translations`.
3. Add the code to `ApplicationLanguageManager::normalizedLanguage()` and
   `systemLanguage()`, and add its native self-name and stable code to `SupportedLanguages`
   in `src/core/supported_languages.h`; the language selector on the General page
   (`GeneralPreferencesPage`) lists them from there.
4. Translate every extracted application message, preserve all placeholders, and provide the
   number of plural forms Qt expects for that locale. Keep English's catalog plural-only.
5. Extend `scripts/check-translations.py` with the locale's expected plural-form count, update
   the language/resource and UI-switch tests. The Windows, AppImage and Flatpak
   builds already install Qt's translations; nothing changes in CI.
6. Run `update_translations`, `python scripts/check-translations.py translations`,
   `release_translations`, the i18n/preferences tests, and the existing application tests.
   Review menus, Preferences, dialogs, and CJK/diacritic rendering in a native desktop session.

Qt's standard-widget translations are merged from `qtbase` into KetupaView's catalogs by
`MERGE_QT_TRANSLATIONS`. This is why Windows deployment uses `windeployqt --no-translations`:
the required Qt and KetupaView strings are already in the executable's embedded resources.
The Linux application uses the same embedded catalogs. If Qt's language catalogs are missing
from the SDK, CMake reports that limitation rather than silently claiming native Qt dialog
translation coverage.
