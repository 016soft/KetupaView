#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QTextStream>

#include "main_window.h"
#include "main_window_smoke_tests.h"
#include "application_bootstrap.h"
#include "process_heap.h"
#include "i18n/application_language_manager.h"
#include "image/cancelled_decode_log_filter.h"
#include "platform/installer_app_mutex.h"
#include "platform/os_integration/integration_manager.h"
#include "platform/startup_diagnostics.h"
#include "performance/navigation_trace_session.h"
#include "performance/performance_diagnostics.h"
#include "theme/application_theme.h"
#include "update/update_release.h"
#include "core/application_log.h"
#include "core/log_categories.h"
#include "core/viewer_preferences.h"
#include "archive/archive_format.h"
#include "core/version.h"

#include <algorithm>
#include <limits>
#include <cstdlib>
#include <memory>
#include <optional>

namespace {

// How long exit waits for background reads to stop (see the end of main).
constexpr int BackgroundShutdownTimeoutMilliseconds = 3000;

bool containsSmokeMode(const QStringList &arguments)
{
    // The diagnostics CI runs on finished packages; every other smoke
    // scenario lives in ketupaview_smoke_tests (tests/smoke/main.cpp).
    static const QStringList smokeOptions{QStringLiteral("--startup-smoke-test"),
                                          QStringLiteral("--viewer-smoke-test")};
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

// KetupaView's Nautilus script passes --context-menu. Nautilus shows the script
// for every selection, so a group the user turned off is explained here, with
// the choice to open the item anyway; the script itself cannot tell the user.
bool confirmContextMenuSelection(const QString &path)
{
    const QString notice = ketupaview::platform::IntegrationManager().contextMenuNotice(path);
    if (notice.isEmpty()) {
        return true;
    }
    QTextStream(stderr) << notice << Qt::endl;
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
        return false;
    }
    QMessageBox box(QMessageBox::Information, QStringLiteral("KetupaView"), notice,
                    QMessageBox::Cancel);
    box.setInformativeText(QCoreApplication::translate("OsIntegration",
        "The file manager shows “View with KetupaView” for every selection. You can turn this group on in Preferences → OS Integration."));
    QPushButton *openAnyway =
        box.addButton(QCoreApplication::translate("OsIntegration", "Open anyway"),
                      QMessageBox::AcceptRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == openAnyway;
}

// Runs the smoke-test scenario the arguments name and returns its exit code.
int runSmokeMode(MainWindowSmokeTests &window, const QStringList &smokeArguments)
{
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
    if (smokeArguments.contains(QStringLiteral("--viewer-smoke-test"))) {
        return window.viewerSmokeTest() ? 0 : 1;
    }
    return 2;
}

} // namespace

int main(int argc, char *argv[])
{
    ketupaview::app::configureProcessHeap();
    QApplication app(argc, argv);
    // Hold the installer/uninstaller detection mutex until this process exits.
    ketupaview::platform::acquireInstallerAppMutex();
    ketupaview::app::ApplicationBootstrap bootstrap(app);
    ketupaview::i18n::ApplicationLanguageManager &languageManager = bootstrap.languageManager();
    const QStringList originalArguments = app.arguments();
    const bool smokeMode = containsSmokeMode(originalArguments);
    QString perfLogPath;
    QString scenario;
    QString initialSource;
    QString initialArchiveEntryPath;
    std::optional<std::size_t> initialArchiveIndex;
    std::optional<ketupaview::update::Version> forcedUpdateVersion;
    QString parseError;
    bool perfHelp = false;
    bool fromContextMenu = false;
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
        parser.addOption({QStringLiteral("force-update"),
                          QCoreApplication::translate(
                              "CommandLine",
                              "For testing: install this released version after the start, even if "
                              "it is older, without asking."),
                          QStringLiteral("version")});
        // Handled before this parser runs (containsSmokeMode); listed for --help.
        parser.addOption({QStringLiteral("startup-smoke-test"),
                          QCoreApplication::translate(
                              "CommandLine",
                              "Diagnostic: open the source, check that it is shown, and exit "
                              "with code 0 if it is (add --expect-empty for an empty folder).")});
        parser.addOption({QStringLiteral("viewer-smoke-test"),
                          QCoreApplication::translate(
                              "CommandLine",
                              "Diagnostic: run the built-in viewer self-test and exit with code "
                              "0 if it passes.")});
        // Passed only by KetupaView's Nautilus script; see confirmContextMenuSelection().
        QCommandLineOption contextMenuOption(QStringLiteral("context-menu"),
                                             QStringLiteral("Started from the Nautilus script."));
        contextMenuOption.setFlags(QCommandLineOption::HiddenFromHelp);
        parser.addOption(contextMenuOption);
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
        if (parser.isSet(QStringLiteral("force-update"))) {
            forcedUpdateVersion =
                ketupaview::update::parseVersion(parser.value(QStringLiteral("force-update")));
            if (!forcedUpdateVersion) {
                reportCliError(QCoreApplication::translate(
                    "CommandLine", "--force-update requires a version such as 1.2.3."));
                return 2;
            }
        }
        const QStringList positional = parser.positionalArguments();
        if (!positional.isEmpty()) {
            initialSource = positional.front();
        }
        fromContextMenu = parser.isSet(contextMenuOption);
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

    if (smokeMode) {
        MainWindowSmokeTests window(nullptr, {}, &languageManager);
        return runSmokeMode(window, smokeArguments);
    }
    if (fromContextMenu && !initialSource.isEmpty() &&
        !confirmContextMenuSelection(initialSource)) {
        return 0;
    }
    MainWindow window(nullptr, {}, &languageManager);
    if (qEnvironmentVariableIsSet("KETUPAVIEW_TEST_CLI_PROBE")) {
        const bool expectEmpty = qEnvironmentVariable("KETUPAVIEW_TEST_CLI_EXPECT_EMPTY") ==
                                 QStringLiteral("1");
        return window.startupSmokeTest(initialSource, expectEmpty,
                                       initialArchiveIndex, initialArchiveEntryPath)
                   ? 0
                   : 1;
    }
    if (!initialSource.isEmpty()) {
        window.openImage(initialSource, 0, QStringLiteral("programmatic"),
                         initialArchiveIndex, initialArchiveEntryPath);
    }
    window.show();
    window.startUpdateChecks(forcedUpdateVersion);
    const int exitCode = app.exec();
    qCInfo(lcKetupaApp) << "KetupaView exiting with code" << exitCode;
    if (!window.shutdownBackgroundWork(BackgroundShutdownTimeoutMilliseconds)) {
        // A worker is blocked in a read the OS does not return from (an
        // unreachable share). It cannot be cancelled portably, and the thread
        // pool destructors would wait for it, keeping a process without a
        // window alive. Everything that must be saved is saved by now:
        // settings and geometry in closeEvent, reading positions in
        // shutdownBackgroundWork, log lines as they are written. The trace
        // session and the performance diagnostics write their files when
        // closed, so they are closed first. Anything new that saves state on
        // destruction must be saved before this point instead.
        qCWarning(lcKetupaApp) << "Background I/O did not stop; exiting without waiting";
        traceSession.reset();
        ketupaview::ui::PerformanceDiagnostics::shutdown();
        ketupaview::ApplicationLog::uninstall();
        std::_Exit(exitCode);
    }
    return exitCode;
}
