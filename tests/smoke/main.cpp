// Runs one smoke-test scenario in a real KetupaView window, started the way
// the application starts (ApplicationBootstrap). Exit code 0 is a pass.
//
//   ketupaview_smoke_tests --smoke-test
//   ketupaview_smoke_tests --preferences-smoke-test
//   ketupaview_smoke_tests --viewer-smoke-test
//   ketupaview_smoke_tests --loading-state-smoke-test
//   ketupaview_smoke_tests --archive-smoke-test <archive> <empty-archive>
//   ketupaview_smoke_tests --startup-smoke-test <source> [--expect-empty]

#include "app/application_bootstrap.h"
#include "main_window_smoke_tests.h"

#include <QApplication>
#include <QStringList>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    ketupaview::app::ApplicationBootstrap bootstrap(app);
    const QStringList arguments = app.arguments();
    if (arguments.size() < 2) {
        return 2;
    }
    MainWindowSmokeTests window(nullptr, {}, &bootstrap.languageManager());
    const QString scenario = arguments.at(1);
    if (scenario == QStringLiteral("--smoke-test")) {
        return window.smokeTest() ? 0 : 1;
    }
    if (scenario == QStringLiteral("--preferences-smoke-test")) {
        return window.preferencesSmokeTest() ? 0 : 1;
    }
    if (scenario == QStringLiteral("--loading-state-smoke-test")) {
        int failedCheck = 0;
        return window.loadingStateSmokeTest(&failedCheck) ? 0 : 10 + failedCheck;
    }
    if (scenario == QStringLiteral("--viewer-smoke-test")) {
        return window.viewerSmokeTest() ? 0 : 1;
    }
    if (scenario == QStringLiteral("--archive-smoke-test")) {
        if (arguments.size() < 4) {
            return 2;
        }
        int failureStep = 0;
        return window.archiveSmokeTest(arguments.at(2), arguments.at(3), &failureStep)
                   ? 0
                   : 40 + failureStep;
    }
    if (scenario == QStringLiteral("--startup-smoke-test")) {
        if (arguments.size() < 3) {
            return 2;
        }
        return window.startupSmokeTest(arguments.at(2),
                                       arguments.contains(QStringLiteral("--expect-empty")))
                   ? 0
                   : 1;
    }
    return 2;
}
