#pragma once

// Checks for a newer KetupaView release and, for the Windows installer and
// the release AppImages, downloads and applies it, then restarts KetupaView.
//
// In the Flatpak it shows the commands that update it instead.
//
// Automatic checks run at most once a day, a while after startup, and only
// in those packages; they never interrupt the user unless a newer version
// exists. "Help > Check for updates" works in every package (others are
// pointed at the download page). Nothing is installed without the
// user choosing "Install and restart".

#include "installed_package.h"
#include "update_client.h"
#include "update_settings.h"
#include "../preferences/automatic_update_checks.h"

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

class QProgressDialog;
class QWidget;

namespace ketupaview::update {

class UpdateController final : public QObject {
public:
    struct Callbacks {
        std::function<void(const QString &)> showToast;
        // Closes the main window (saving its state) and ends the event loop.
        std::function<void()> closeApplication;
    };

    // package: detectInstalledPackage() in the application; tests pass their own.
    UpdateController(QWidget *window, QString settingsFilePath,
                     std::optional<InstalledPackage> package, Callbacks callbacks,
                     QObject *parent = nullptr);

    // Called once the main window is shown: reports the result of an update
    // the previous run applied, then schedules the automatic check.
    // forcedVersion (--force-update, for testing): installs exactly that release
    // instead, older or newer, without asking; the checksum is still verified.
    void startAfterLaunch(std::optional<Version> forcedVersion = std::nullopt);
    void checkInteractively();
    // The Preferences option; empty when this package never checks on its own.
    [[nodiscard]] AutomaticUpdateChecksAccess automaticChecksAccess();

private:
    enum class Mode { Automatic, Interactive };

    void reportPreviousUpdate();
    void check(Mode mode);
    void handleRelease(Mode mode, std::optional<ReleaseInfo> release, FeedError error,
                       const QString &message);
    void forceUpdate(const Version &version);
    void offer(const UpdateOffer &offer, bool canInstall);
    void install(const UpdateOffer &offer);
    void download(const UpdateOffer &offer, const QString &expectedSha256);
    void apply(const UpdateOffer &offer, const QString &stagedPath);
    void applyWindowsInstaller(const QString &toVersion, const QString &installerPath,
                               bool silent);
    void applyAppImage(const UpdateOffer &offer, const QString &stagedPath);
    void fail(const QString &message);
    void showProgress(const QString &label);
    void closeProgress();

    QPointer<QWidget> window_;
    UpdateSettings settings_;
    Callbacks callbacks_;
    std::optional<InstalledPackage> package_;
    UpdateClient *client_ = nullptr;
    QPointer<QProgressDialog> progress_;
    bool busy_ = false;
    bool cancelRequested_ = false;
};

} // namespace ketupaview::update
