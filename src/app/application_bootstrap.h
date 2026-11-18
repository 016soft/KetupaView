#pragma once

#include <memory>

class QApplication;

namespace ketupaview::i18n {
class ApplicationLanguageManager;
}

namespace ketupaview::app {

// Everything KetupaView does at start-up before it reads its command line:
// Qt style and image limits, the test settings root, application metadata,
// the application log and the UI language. The application and the
// smoke-test executable both start this way, so the scenarios run in the
// environment users get.
class ApplicationBootstrap final {
public:
    explicit ApplicationBootstrap(QApplication &app);
    ~ApplicationBootstrap();

    ApplicationBootstrap(const ApplicationBootstrap &) = delete;
    ApplicationBootstrap &operator=(const ApplicationBootstrap &) = delete;

    [[nodiscard]] ketupaview::i18n::ApplicationLanguageManager &languageManager() noexcept;

private:
    std::unique_ptr<ketupaview::i18n::ApplicationLanguageManager> languageManager_;
};

} // namespace ketupaview::app
