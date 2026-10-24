#pragma once

#include <QString>
#include <QStringList>

#include <memory>

class QCoreApplication;
class QTranslator;

namespace ketupaview::i18n {

class ApplicationLanguageManager final {
public:
    explicit ApplicationLanguageManager(QCoreApplication *application,
                                        QString resourcePrefix = QStringLiteral(":/i18n"));
    ~ApplicationLanguageManager();

    ApplicationLanguageManager(const ApplicationLanguageManager &) = delete;
    ApplicationLanguageManager &operator=(const ApplicationLanguageManager &) = delete;

    // Returns the effective catalog language. Invalid requests are treated as system mode.
    [[nodiscard]] QString activate(const QString &requestedLanguage,
                                   const QStringList &systemUiLanguages = {});
    [[nodiscard]] QString requestedLanguage() const;
    [[nodiscard]] QString effectiveLanguage() const;

    [[nodiscard]] static QString normalizedLanguage(const QString &language);
    [[nodiscard]] static QString systemLanguage(const QStringList &uiLanguages);
    [[nodiscard]] static QString catalogResourcePath(const QString &language);

private:
    QCoreApplication *application_ = nullptr;
    QString resourcePrefix_;
    QString requestedLanguage_ = QStringLiteral("system");
    QString effectiveLanguage_ = QStringLiteral("en");
    std::unique_ptr<QTranslator> translator_;
};

} // namespace ketupaview::i18n
