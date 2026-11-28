#pragma once

#include "main_window.h"

#include <QScopeGuard>
#include <QString>

#include <utility>

// The smoke-test scenarios: they drive a real MainWindow through its private
// state (MainWindow names this class a friend) and are not part of the
// shipped application, except viewerSmokeTest (see src/main.cpp).
class MainWindowSmokeTests final : public MainWindow {
public:
    using MainWindow::MainWindow;

    [[nodiscard]] bool smokeTest() const;
    [[nodiscard]] bool viewerSmokeTest();
    [[nodiscard]] bool animationPlaybackSmokeTest(const QString &imagePath,
                                                  const QString &archivePath,
                                                  const QString &archiveEntryPath);
    [[nodiscard]] bool preferencesSmokeTest();
    [[nodiscard]] bool archiveSmokeTest(const QString &archivePath,
                                        const QString &emptyArchivePath,
                                        int *failureStep = nullptr);
    [[nodiscard]] bool rarArchiveSmokeTest(const QString &rar3Path,
                                           const QString &rar5Path,
                                           const QString &solidRar5Path,
                                           const QString &cbrPath,
                                           int *failureStep = nullptr);
    [[nodiscard]] bool archiveSizeLimitSmokeTest(const QString &archivePath,
                                                 int *failureStep = nullptr);
    [[nodiscard]] bool dragDropSmokeTest(const QString &path,
                                         const QString &expectedEntryPath = {});
    // Opens `archivePath` (at least three image pages, all fitting in the
    // overview window), shows its thumbnail overview, waits for every
    // thumbnail and clicks the third. With a
    // `screenshotPath`, saves the overview window there.
    [[nodiscard]] bool thumbnailOverviewSmokeTest(const QString &archivePath,
                                                  const QString &screenshotPath = {});

private:
    // The scenarios step through pages programmatically and check that each
    // one loads, so pages turned quickly must not be skipped (that skipping
    // is covered by ketupaview_page_step_scheduler_tests). Restored when the
    // returned guard ends.
    [[nodiscard]] auto loadEveryPageStep()
    {
        const int previous = std::exchange(preferences_.pageTurnSettleMilliseconds, 0);
        return qScopeGuard([this, previous] { preferences_.pageTurnSettleMilliseconds = previous; });
    }
};
