#include "application_bootstrap.h"

#include "../i18n/application_language_manager.h"
#include "../performance/performance_diagnostics.h"
#include "../image/cancelled_decode_log_filter.h"
#include "../platform/os_integration/integration_manager.h"
#include "../platform/startup_diagnostics.h"
#include "../ui/application_theme.h"

#include <ketupaview/core/application_log.h>
#include <ketupaview/core/viewer_preferences.h>
#include <ketupaview/version.h>

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QTextStream>

namespace ketupaview::app {

ApplicationBootstrap::ApplicationBootstrap(QApplication &app)
{
    ketupaview::ui::applyPaletteAwareWindowsStyleFallback(app);
#ifdef Q_OS_LINUX
    if (qEnvironmentVariableIsSet("KETUPAVIEW_QT_STYLE_DIAGNOSTICS")) {
        QTextStream(stderr)
            << "KetupaView Qt " << qVersion()
            << " platform=" << QGuiApplication::platformName()
            << " style=" << app.style()->metaObject()->className()
            << " availableStyles=" << QStyleFactory::keys().join(QLatin1Char(','))
            << " font=" << app.font().family() << '/' << app.font().pointSizeF()
            << " QT_STYLE_OVERRIDE=" << qEnvironmentVariable("QT_STYLE_OVERRIDE")
            << Qt::endl;
    }
#endif
    const QString testSettingsRoot = qEnvironmentVariable("KETUPAVIEW_TEST_SETTINGS_ROOT");
    if (!testSettingsRoot.isEmpty()) {
        QDir().mkpath(testSettingsRoot);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, testSettingsRoot);
    }
    QImageReader::setAllocationLimit(512);
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath());
    QCoreApplication::setOrganizationName(QStringLiteral("KetupaView"));
    QApplication::setApplicationName(QStringLiteral("KetupaView"));
    QCoreApplication::setApplicationVersion(QStringLiteral(KETUPAVIEW_VERSION_STRING));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/ketupaview.png")));
#ifdef Q_OS_LINUX
    // Wayland matches windows to desktop entries only by app ID, which Qt takes
    // from desktopFileName; unset, it would be the executable's base name
    // ("AppRun" in an AppImage), so the taskbar showed no icon or entry.
    QGuiApplication::setDesktopFileName(ketupaview::platform::IntegrationManager().desktopFileId());
#endif

    QSettings languageSettings(QSettings::IniFormat, QSettings::UserScope,
                               QStringLiteral("KetupaView"), QStringLiteral("KetupaView"));
    const QString testLanguage = qEnvironmentVariable("KETUPAVIEW_TEST_LANGUAGE");
    if (!testSettingsRoot.isEmpty() && !testLanguage.isEmpty()) {
        languageSettings.setValue(ketupaview::generalSettingsKey(u"language"), testLanguage);
        languageSettings.sync();
    }
    const ketupaview::ViewerPreferences startupPreferences =
        ketupaview::ViewerPreferences::load(languageSettings);
    // The log lives beside the settings file (respecting test/custom settings
    // roots) and starts before anything else can fail. The JPEG cancellation
    // filter is installed after it, so the messages it drops are not logged.
    ketupaview::ApplicationLog::install(ketupaview::ApplicationLog::optionsFor(
        ketupaview::logFilePathForSettingsFile(languageSettings.fileName()),
        startupPreferences.logging));
    ketupaview::ui::logStartupDiagnostics();
    // Measuring starts when the main window applies the preferences, after
    // the command line had the chance to start a --perf-log trace instead.
    ketupaview::ui::PerformanceDiagnostics::install(
        ketupaview::diagnosticsDirectoryForSettingsFile(languageSettings.fileName()));
    ketupaview::ui::installCancelledDecodeLogFilter();
    languageManager_ = std::make_unique<ketupaview::i18n::ApplicationLanguageManager>(&app);
    const QString effectiveLanguage = languageManager_->activate(startupPreferences.language);
    if (startupPreferences.language != QStringLiteral("system") &&
        startupPreferences.language != effectiveLanguage) {
        languageSettings.setValue(ketupaview::generalSettingsKey(u"language"), effectiveLanguage);
        languageSettings.sync();
    }

}

ApplicationBootstrap::~ApplicationBootstrap()
{
    // Every return from main() passes here, after the window is gone and its
    // background work has stopped: write the performance report, if measuring.
    ketupaview::ui::PerformanceDiagnostics::shutdown();
}

ketupaview::i18n::ApplicationLanguageManager &ApplicationBootstrap::languageManager() noexcept
{
    return *languageManager_;
}

} // namespace ketupaview::app
