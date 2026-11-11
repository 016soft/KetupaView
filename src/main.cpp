#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QMessageBox>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QTextStream>

#include "main_window.h"
#include "i18n/application_language_manager.h"
#include "image/cancelled_decode_log_filter.h"
#include "platform/startup_diagnostics.h"
#include "performance/navigation_trace_session.h"
#include "ui/application_theme.h"
#include <ketupaview/core/application_log.h>
#include <ketupaview/core/log_categories.h>
#include <ketupaview/core/viewer_preferences.h>
#include <ketupaview/archive/archive_format.h>
#include <ketupaview/version.h>

#include <algorithm>
#include <limits>
#include <cstdlib>
#include <memory>
#include <optional>

#ifdef Q_OS_WIN
// Windows headers must not redefine std::min/std::max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

// How long exit waits for background reads to stop (see the end of main).
constexpr int BackgroundShutdownTimeoutMilliseconds = 3000;

#ifdef Q_OS_WIN
// Inno Setup's AppMutex looks for this named mutex before setup/uninstall.
// Each KetupaView process keeps a handle until it exits. This intentionally
// does NOT prevent multiple independent KetupaView instances from running.
class InstallerAppMutex final {
public:
    InstallerAppMutex()
        : handle_(::CreateMutexW(nullptr, FALSE, L"Local\\KetupaView.Running.B454A651-783F-4A39-8AF1-043EA3C08721"))
    {
    }

    ~InstallerAppMutex()
    {
        if (handle_ != nullptr) {
            ::CloseHandle(handle_);
        }
    }

    InstallerAppMutex(const InstallerAppMutex &) = delete;
    InstallerAppMutex &operator=(const InstallerAppMutex &) = delete;

private:
    HANDLE handle_ = nullptr;
};
#endif


bool containsSmokeMode(const QStringList &arguments)
{
    static const QStringList smokeOptions{
        QStringLiteral("--startup-smoke-test"), QStringLiteral("--smoke-test"),
        QStringLiteral("--preferences-smoke-test"), QStringLiteral("--viewer-smoke-test"),
        QStringLiteral("--archive-smoke-test")};
    return std::any_of(arguments.cbegin(), arguments.cend(), [&](const QString &argument) {
        return smokeOptions.contains(argument);
    });
}

QStringList stripPerfOptions(const QStringList &arguments, QString *logPath,
                             QString *scenario, bool *scenarioProvided,
                             bool *perfHelp, QString *error)
{
    QStringList filtered;
    filtered.reserve(arguments.size());
    if (!arguments.isEmpty()) {
        filtered.push_back(arguments.front());
    }
    for (qsizetype index = 1; index < arguments.size(); ++index) {
        const QString argument = arguments.at(index);
        if (argument == QStringLiteral("--perf-log") ||
            argument == QStringLiteral("--perf-scenario")) {
            if (index + 1 >= arguments.size()) {
                *error = QCoreApplication::translate("CommandLine", "%1 requires a value.")
                             .arg(argument);
                return {};
            }
            const QString value = arguments.at(++index);
            if (argument == QStringLiteral("--perf-log")) {
                *logPath = value;
            } else {
                *scenario = value;
                *scenarioProvided = true;
            }
        } else if (argument == QStringLiteral("--perf-help")) {
            *perfHelp = true;
        } else {
            filtered.push_back(argument);
        }
    }
    return filtered;
}

bool isArchivePath(const QString &path)
{
    return ketupaview::archive::isArchiveFormat(
        ketupaview::archive::archiveFormatForPath(path));
}

void printPerfHelp()
{
    const QString help = QCoreApplication::translate("CommandLine",
        "KetupaView manual navigation diagnostics (opt-in):\n"
        "  ketupaview --perf-log <absolute-local-jsonl-path> [--perf-scenario <label>] [source]\n"
        "  --perf-log creates a new file and refuses to overwrite an existing file.\n"
        "  Choose a local destination yourself; source paths and names are not logged.\n"
        "  --perf-scenario accepts 1-48 ASCII letters, digits, '_' or '-'.\n"
        "  Qt canvas paint is measured; native compositor presentation is unmeasured.");
    QTextStream(stdout) << help << Qt::endl;
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        QMessageBox::information(nullptr,
                                 QCoreApplication::translate("CommandLine",
                                                             "KetupaView performance logging"),
                                 help);
    }
}

void reportCliError(const QString &message)
{
    QTextStream(stderr) << message << Qt::endl;
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        QMessageBox::critical(nullptr,
                              QCoreApplication::translate("CommandLine", "KetupaView could not start"),
                              message);
    }
}

bool validateTraceArguments(const QString &path, const QString &scenario, QString *error)
{
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        *error = QCoreApplication::translate(
            "CommandLine", "--perf-log requires a non-empty absolute file path.");
        return false;
    }
    if (!scenario.isEmpty() && !ketupaview::ui::isValidNavigationPerfScenario(scenario)) {
        *error = QCoreApplication::translate(
            "CommandLine", "--perf-scenario must be 1-48 ASCII letters, digits, '_' or '-'.");
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    // Hold the installer/uninstaller detection mutex until this process exits.
    const InstallerAppMutex installerAppMutex;
#endif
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

    QSettings languageSettings(QSettings::IniFormat, QSettings::UserScope,
                               QStringLiteral("KetupaView"), QStringLiteral("KetupaView"));
    const QString testLanguage = qEnvironmentVariable("KETUPAVIEW_TEST_LANGUAGE");
    if (!testSettingsRoot.isEmpty() && !testLanguage.isEmpty()) {
        languageSettings.setValue(QStringLiteral("general/language"), testLanguage);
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
    ketupaview::ui::installCancelledDecodeLogFilter();
    ketupaview::i18n::ApplicationLanguageManager languageManager(&app);
    const QString effectiveLanguage = languageManager.activate(startupPreferences.language);
    if (startupPreferences.language != QStringLiteral("system") &&
        startupPreferences.language != effectiveLanguage) {
        languageSettings.setValue(QStringLiteral("general/language"), effectiveLanguage);
        languageSettings.sync();
    }

    const QStringList originalArguments = app.arguments();
    const bool smokeMode = containsSmokeMode(originalArguments);
    QString perfLogPath;
    QString scenario;
    QString initialSource;
    QString initialArchiveEntryPath;
    std::optional<std::size_t> initialArchiveIndex;
    QString parseError;
    bool perfHelp = false;
    bool scenarioProvided = false;
    QStringList smokeArguments;

    if (smokeMode) {
        smokeArguments = stripPerfOptions(originalArguments, &perfLogPath, &scenario,
                                          &scenarioProvided, &perfHelp, &parseError);
        if (!parseError.isEmpty()) {
            reportCliError(parseError);
            return 2;
        }
    } else {
        QCommandLineParser parser;
        parser.setApplicationDescription(
            QCoreApplication::translate(
                "CommandLine", "KetupaView image viewer with optional private navigation timing logs."));
        parser.addHelpOption();
        parser.addVersionOption();
        parser.addOption({QStringLiteral("perf-log"),
                          QCoreApplication::translate(
                              "CommandLine",
                              "Record an opt-in JSONL navigation trace to a new, "
                              "explicitly selected local file."),
                          QStringLiteral("absolute-file-path")});
        parser.addOption({QStringLiteral("perf-scenario"),
                          QCoreApplication::translate(
                              "CommandLine", "Attach a sanitized scenario label to the trace."),
                          QStringLiteral("label")});
        parser.addOption({QStringLiteral("perf-help"),
                          QCoreApplication::translate(
                              "CommandLine",
                              "Show privacy and usage information for performance logging.")});
        parser.addOption({QStringLiteral("archive-index"),
                           QCoreApplication::translate(
                               "CommandLine",
                               "Open a zero-based image index from the archive source."),
                           QStringLiteral("index")});
        parser.addOption({QStringLiteral("archive-entry"),
                           QCoreApplication::translate(
                               "CommandLine",
                               "Open this exact image member from the archive source."),
                           QStringLiteral("member-path")});
        parser.addPositionalArgument(QStringLiteral("source"),
                                      QCoreApplication::translate(
                                          "CommandLine",
                                          "Optional image, folder, or archive paths; only the first is opened."),
                                      QStringLiteral("[source ...]"));
        parser.process(app);
        if (parser.isSet(QStringLiteral("perf-help"))) {
            printPerfHelp();
            return 0;
        }
        if (parser.isSet(QStringLiteral("perf-log"))) {
            perfLogPath = parser.value(QStringLiteral("perf-log"));
        }
        if (parser.isSet(QStringLiteral("perf-scenario"))) {
            scenario = parser.value(QStringLiteral("perf-scenario"));
            scenarioProvided = true;
        }
        if (scenarioProvided && perfLogPath.isEmpty()) {
            reportCliError(QCoreApplication::translate(
                "CommandLine", "--perf-scenario requires --perf-log."));
            return 2;
        }
        const QStringList positional = parser.positionalArguments();
        if (!positional.isEmpty()) {
            initialSource = positional.front();
        }
        const bool hasArchiveIndex = parser.isSet(QStringLiteral("archive-index"));
        const bool hasArchiveEntry = parser.isSet(QStringLiteral("archive-entry"));
        if (hasArchiveIndex && hasArchiveEntry) {
            reportCliError(QCoreApplication::translate(
                "CommandLine", "Use either --archive-index or --archive-entry, not both."));
            return 2;
        }
        if ((hasArchiveIndex || hasArchiveEntry) &&
            (initialSource.isEmpty() || !isArchivePath(initialSource))) {
            reportCliError(QCoreApplication::translate(
                "CommandLine", "Archive image options require an archive source path."));
            return 2;
        }
        if (hasArchiveIndex) {
            bool validIndex = false;
            const qulonglong parsedIndex =
                parser.value(QStringLiteral("archive-index")).toULongLong(&validIndex, 10);
            if (!validIndex || parsedIndex > std::numeric_limits<std::size_t>::max()) {
                reportCliError(QCoreApplication::translate(
                    "CommandLine", "--archive-index requires a non-negative integer."));
                return 2;
            }
            initialArchiveIndex = static_cast<std::size_t>(parsedIndex);
        }
        if (hasArchiveEntry) {
            initialArchiveEntryPath = parser.value(QStringLiteral("archive-entry"));
            if (initialArchiveEntryPath.isEmpty()) {
                reportCliError(QCoreApplication::translate(
                    "CommandLine", "--archive-entry requires a non-empty member path."));
                return 2;
            }
        }
        smokeArguments = originalArguments;
    }

    if (perfHelp) {
        printPerfHelp();
        if (perfLogPath.isEmpty()) {
            return 0;
        }
    }
    if (scenarioProvided && perfLogPath.isEmpty()) {
        reportCliError(QCoreApplication::translate(
            "CommandLine", "--perf-scenario requires --perf-log."));
        return 2;
    }
    if (scenarioProvided && !ketupaview::ui::isValidNavigationPerfScenario(scenario)) {
        reportCliError(QCoreApplication::translate(
            "CommandLine", "--perf-scenario must be 1-48 ASCII letters, digits, '_' or '-'."));
        return 2;
    }
    if (scenario.isEmpty()) {
        scenario = QStringLiteral("unspecified");
    }
    if (!perfLogPath.isEmpty() &&
        !validateTraceArguments(perfLogPath, scenario, &parseError)) {
        reportCliError(parseError);
        return 2;
    }

    std::unique_ptr<ketupaview::ui::NavigationTraceSession> traceSession;
    if (!perfLogPath.isEmpty()) {
        QString errorMessage;
        traceSession = std::make_unique<ketupaview::ui::NavigationTraceSession>(
            perfLogPath, scenario, &errorMessage);
        if (!traceSession->isActive()) {
            reportCliError(errorMessage);
            return 2;
        }
    }

    MainWindow window(nullptr, {}, &languageManager);
    if (!smokeMode && qEnvironmentVariableIsSet("KETUPAVIEW_TEST_CLI_PROBE")) {
        const bool expectEmpty = qEnvironmentVariable("KETUPAVIEW_TEST_CLI_EXPECT_EMPTY") ==
                                 QStringLiteral("1");
        return window.startupSmokeTest(initialSource, expectEmpty,
                                       initialArchiveIndex, initialArchiveEntryPath)
                   ? 0
                   : 1;
    }
    if (smokeMode) {
        if (smokeArguments.contains(QStringLiteral("--startup-smoke-test"))) {
            const int optionIndex = smokeArguments.indexOf(QStringLiteral("--startup-smoke-test"));
            if (smokeArguments.size() < 3) {
                return 2;
            }
            const qsizetype sourceIndex =
                optionIndex == 1 || smokeArguments.at(1) == QStringLiteral("--") ? 2 : 1;
            if (sourceIndex >= smokeArguments.size()) {
                return 2;
            }
            const QString path = smokeArguments.at(sourceIndex);
            return window.startupSmokeTest(
                       path, smokeArguments.contains(QStringLiteral("--expect-empty")))
                       ? 0
                       : 1;
        }
        if (smokeArguments.contains(QStringLiteral("--smoke-test"))) {
            return window.smokeTest() ? 0 : 1;
        }
        if (smokeArguments.contains(QStringLiteral("--preferences-smoke-test"))) {
            return window.preferencesSmokeTest() ? 0 : 1;
        }
        if (smokeArguments.contains(QStringLiteral("--viewer-smoke-test"))) {
            return window.viewerSmokeTest() ? 0 : 1;
        }
        if (smokeArguments.contains(QStringLiteral("--archive-smoke-test"))) {
            const int optionIndex = smokeArguments.indexOf(QStringLiteral("--archive-smoke-test"));
            if (optionIndex < 1 || smokeArguments.size() < optionIndex + 3) {
                return 2;
            }
            int failureStep = 0;
            return window.archiveSmokeTest(smokeArguments.at(optionIndex + 1),
                                           smokeArguments.at(optionIndex + 2), &failureStep)
                       ? 0
                       : 40 + failureStep;
        }
        return 2;
    }

    if (!initialSource.isEmpty()) {
        window.openImage(initialSource, 0, QStringLiteral("programmatic"),
                         initialArchiveIndex, initialArchiveEntryPath);
    }
    window.show();
    const int exitCode = app.exec();
    qCInfo(lcKetupaApp) << "KetupaView exiting with code" << exitCode;
    if (!window.shutdownBackgroundWork(BackgroundShutdownTimeoutMilliseconds)) {
        // A worker is blocked in a read the OS does not return from (an
        // unreachable share). It cannot be cancelled portably, and the thread
        // pool destructors would wait for it, keeping a process without a
        // window alive. Everything that must be saved is saved by now:
        // settings and geometry in closeEvent, reading positions in
        // shutdownBackgroundWork, log lines as they are written. The trace
        // session writes its file when destroyed, so it is closed first.
        // Anything new that saves state on destruction must be saved before
        // this point instead.
        qCWarning(lcKetupaApp) << "Background I/O did not stop; exiting without waiting";
        traceSession.reset();
        ketupaview::ApplicationLog::uninstall();
        std::_Exit(exitCode);
    }
    return exitCode;
}
