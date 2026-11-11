#pragma once

#include "main_window.h"

#include <QString>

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
};
