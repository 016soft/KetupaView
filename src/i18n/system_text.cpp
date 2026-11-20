#include "system_text.h"

#include "application_language_manager.h"

#include <ketupaview/core/supported_languages.h>

#include <QHash>
#include <QLocale>
#include <QMutex>
#include <QMutexLocker>
#include <QTranslator>

#include <memory>

namespace ketupaview::i18n {
namespace {

// Loaded catalogs by language (nullptr: none embedded), kept for the
// process lifetime; integration code may run off the GUI thread.
const QTranslator *catalog(const QString &language)
{
    static QMutex mutex;
    static QHash<QString, std::shared_ptr<QTranslator>> catalogs;
    const QMutexLocker locker(&mutex);
    const auto found = catalogs.constFind(language);
    if (found != catalogs.cend()) {
        return found->get();
    }
    auto translator = std::make_shared<QTranslator>();
    if (!translator->load(ApplicationLanguageManager::catalogResourcePath(language))) {
        translator.reset();
    }
    catalogs.insert(language, translator);
    return translator.get();
}

} // namespace

QString translateFor(const QString &language, const char *context, const char *sourceText)
{
    const QString source = QString::fromUtf8(sourceText);
    if (language == SourceLanguageCode) {
        return source;
    }
    const QTranslator *translator = catalog(language);
    const QString translated =
        translator != nullptr ? translator->translate(context, sourceText) : QString();
    return translated.isEmpty() ? source : translated;
}

QString systemUiLanguage()
{
    return ApplicationLanguageManager::systemLanguage(QLocale::system().uiLanguages());
}

QString translateForSystem(const char *context, const char *sourceText)
{
    return translateFor(systemUiLanguage(), context, sourceText);
}

QList<LocalizedText> translationsOf(const char *context, const char *sourceText)
{
    QList<LocalizedText> result;
    const QString source = QString::fromUtf8(sourceText);
    for (const SupportedLanguage &language : SupportedLanguages) {
        const QString code = language.code.toString();
        if (code == SourceLanguageCode) {
            continue;
        }
        const QString text = translateFor(code, context, sourceText);
        if (text != source) {
            result.append({code, text});
        }
    }
    return result;
}

} // namespace ketupaview::i18n
