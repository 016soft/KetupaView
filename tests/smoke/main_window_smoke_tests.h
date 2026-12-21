#pragma once

#include "app/main_window.h"
#include "navigation/navigation_commands.h"
#include "commands/viewer_command_dispatcher.h"

#include <QScopeGuard>
#include <QString>

#include <utility>

// The smoke-test scenarios: they drive a real MainWindow through its private
// state (MainWindow names this class a friend) and are not part of the
// shipped application, except viewerSmokeTest (see src/app/main.cpp).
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
    // What the loading indicator shows for each kind of wait; `failedCheck`
    // receives the number of the first failed check.
    [[nodiscard]] bool loadingStateSmokeTest(int *failedCheck = nullptr);
    [[nodiscard]] bool dragDropSmokeTest(const QString &path,
                                         const QString &expectedEntryPath = {});
    // Opens `archivePath` (at least three image pages, all fitting in the
    // overview window), shows its thumbnail overview, waits for every
    // thumbnail and clicks the third. With a
    // `screenshotPath`, saves the overview window there.
    [[nodiscard]] bool thumbnailOverviewSmokeTest(const QString &archivePath,
                                                  const QString &screenshotPath = {});

private:
    // Page and collection steps and commands as the keyboard would send them.
    void navigate(bool forward) { navigationCommands_->navigatePage(forward); }
    void navigateCollection(bool forward) { navigationCommands_->navigateCollection(forward); }
    void dispatchCommand(ketupaview::ViewerCommand command,
                         std::optional<QPointF> pointerPosition = std::nullopt,
                         const QString &input = QStringLiteral("unknown"))
    {
        commands_->dispatch(command, pointerPosition, input);
    }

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
