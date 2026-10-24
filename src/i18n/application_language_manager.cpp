#include "application_language_manager.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

#include <utility>

namespace ketupaview::i18n {
namespace {

QString languageFromTag(QString tag)
{
    tag = tag.trimmed().toLower();
    const qsizetype separator = tag.indexOf(QChar('-')) >= 0
                                    ? tag.indexOf(QChar('-'))
                                    : tag.indexOf(QChar('_'));
    if (separator >= 0) {
        tag.truncate(separator);
    }
    return tag;
}

} // namespace

ApplicationLanguageManager::ApplicationLanguageManager(QCoreApplication *application,
                                                       QString resourcePrefix)
    : application_(application)
    , resourcePrefix_(std::move(resourcePrefix))
{
}

ApplicationLanguageManager::~ApplicationLanguageManager()
{
    if (application_ != nullptr && translator_) {
        application_->removeTranslator(translator_.get());
    }
}

QString ApplicationLanguageManager::activate(const QString &requestedLanguage,
                                              const QStringList &systemUiLanguages)
{
    requestedLanguage_ = normalizedLanguage(requestedLanguage);
    QString target = requestedLanguage_ == QStringLiteral("system")
                         ? systemLanguage(systemUiLanguages.isEmpty()
                                              ? QLocale::system().uiLanguages()
                                              : systemUiLanguages)
                         : requestedLanguage_;
    if (target == effectiveLanguage_ && translator_) {
        return effectiveLanguage_;
    }

    auto load = [this](const QString &language) -> std::unique_ptr<QTranslator> {
        if (application_ == nullptr) {
            return {};
        }
        auto candidate = std::make_unique<QTranslator>();
        const QString resource = resourcePrefix_ + QLatin1Char('/') +
                                 QStringLiteral("ketupaview_%1.qm").arg(language);
        return candidate->load(resource) ? std::move(candidate) : nullptr;
    };

    std::unique_ptr<QTranslator> replacement = load(target);
    if (!replacement && target != QStringLiteral("en")) {
        target = QStringLiteral("en");
        replacement = load(target);
    }

    if (application_ != nullptr && replacement) {
        // Install before removing the old catalog so user-facing widgets never
        // receive a language-change event with no selected translator.
        if (application_->installTranslator(replacement.get())) {
            if (translator_) {
                application_->removeTranslator(translator_.get());
            }
            translator_ = std::move(replacement);
        } else {
            target = translator_ ? effectiveLanguage_ : QStringLiteral("en");
        }
    } else if (application_ != nullptr && translator_) {
        application_->removeTranslator(translator_.get());
        translator_.reset();
    }

    effectiveLanguage_ = target;
    return effectiveLanguage_;
}

QString ApplicationLanguageManager::requestedLanguage() const
{
    return requestedLanguage_;
}

QString ApplicationLanguageManager::effectiveLanguage() const
{
    return effectiveLanguage_;
}

QString ApplicationLanguageManager::normalizedLanguage(const QString &language)
{
    const QString code = language.trimmed().toLower();
    if (code == QStringLiteral("system") || code == QStringLiteral("en") ||
        code == QStringLiteral("hu") || code == QStringLiteral("ja") ||
        code == QStringLiteral("de") || code == QStringLiteral("it")) {
        return code;
    }
    return QStringLiteral("system");
}

QString ApplicationLanguageManager::systemLanguage(const QStringList &uiLanguages)
{
    for (const QString &tag : uiLanguages) {
        const QString code = languageFromTag(tag);
        if (code == QStringLiteral("hu") || code == QStringLiteral("ja") ||
            code == QStringLiteral("de") || code == QStringLiteral("it") ||
            code == QStringLiteral("en")) {
            return code;
        }
    }
    return QStringLiteral("en");
}

QString ApplicationLanguageManager::catalogResourcePath(const QString &language)
{
    return QStringLiteral(":/i18n/ketupaview_%1.qm").arg(language);
}

} // namespace ketupaview::i18n
