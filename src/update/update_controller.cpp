#include "update_controller.h"

#include "flatpak_update_dialog.h"
#include "package_installer.h"
#include "update_dialogs.h"
#include "../platform/installer_app_mutex.h"

#include "core/log_categories.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProgressDialog>
#include <QTimer>
#include <QWidget>

namespace ketupaview::update {
namespace {

// The automatic check waits until startup work (the first image) is done.
constexpr int AutomaticCheckDelayMilliseconds = 20000;
constexpr qint64 AutomaticCheckIntervalSeconds = 24 * 60 * 60;
// An unreported update older than this is forgotten rather than reported.
constexpr qint64 PendingUpdateLifetimeDays = 7;
constexpr qint64 MaximumChecksumsBytes = 64 * 1024;
const QString WindowsInstallerLogName = QStringLiteral("KetupaView-update.log");

std::optional<Version> runningVersion()
{
    return parseVersion(QCoreApplication::applicationVersion());
}

} // namespace

UpdateController::UpdateController(QWidget *window, QString settingsFilePath,
                                   std::optional<InstalledPackage> package, Callbacks callbacks,
                                   QObject *parent)
    : QObject(parent)
    , window_(window)
    , settings_(std::move(settingsFilePath))
    , callbacks_(std::move(callbacks))
    , package_(std::move(package))
    , client_(new UpdateClient(UpdateFeedConfig::fromEnvironment(), this))
{
}

void UpdateController::startAfterLaunch(std::optional<Version> forcedVersion)
{
    if (forcedVersion) {
        QTimer::singleShot(0, this, [this, version = *forcedVersion] {
            reportPreviousUpdate();
            forceUpdate(version);
        });
        return;
    }
    QTimer::singleShot(0, this, [this] { reportPreviousUpdate(); });
    if (!package_ || !settings_.automaticChecks()) {
        return;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDateTime lastCheck = settings_.lastCheck();
    if (lastCheck.isValid() && lastCheck <= now &&
        lastCheck.secsTo(now) < AutomaticCheckIntervalSeconds) {
        return;
    }
    QTimer::singleShot(AutomaticCheckDelayMilliseconds, this, [this] {
        if (!busy_ && settings_.automaticChecks()) {
            check(Mode::Automatic);
        }
    });
}

void UpdateController::checkInteractively()
{
    if (busy_) {
        callbacks_.showToast(QCoreApplication::translate("UpdateController", "Already checking for updates"));
        return;
    }
    check(Mode::Interactive);
}

AutomaticUpdateChecksAccess UpdateController::automaticChecksAccess()
{
    if (!package_) {
        return {};
    }
    return {[this] { return settings_.automaticChecks(); },
            [this](bool enabled) { settings_.setAutomaticChecks(enabled); }};
}

void UpdateController::reportPreviousUpdate()
{
    const std::optional<PendingUpdate> pending = settings_.pendingUpdate();
    if (!pending) {
        return;
    }
    settings_.clearPendingUpdate();
    const QString current = QCoreApplication::applicationVersion();
    if (pending->toVersion == current) {
        if (!pending->packagePath.isEmpty()) {
            QFile::remove(pending->packagePath);
        }
        if (!pending->logPath.isEmpty()) {
            QFile::remove(pending->logPath);
        }
        qCInfo(lcKetupaApp) << "Updated from" << pending->fromVersion << "to" << current;
        callbacks_.showToast(QCoreApplication::translate("UpdateController", "KetupaView was updated to %1").arg(current));
        return;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (pending->fromVersion != current || !pending->startedAt.isValid() ||
        pending->startedAt.daysTo(now) > PendingUpdateLifetimeDays) {
        return;
    }
    qCWarning(lcKetupaApp) << "The update to" << pending->toVersion << "did not complete";
    const bool installerAvailable = package_ && package_->kind == PackageKind::WindowsInstaller &&
                                    QFileInfo(pending->packagePath).isFile();
    if (showFailedUpdate(window_, *pending, installerAvailable) ==
        FailedUpdateChoice::RunInstaller) {
        applyWindowsInstaller(pending->toVersion, pending->packagePath, false);
    }
}

void UpdateController::check(Mode mode)
{
    busy_ = true;
    client_->fetchLatestRelease([this, mode](std::optional<ReleaseInfo> release, FeedError error,
                                             const QString &message) {
        busy_ = false;
        handleRelease(mode, std::move(release), error, message);
    });
}

void UpdateController::handleRelease(Mode mode, std::optional<ReleaseInfo> release,
                                     FeedError error, const QString &message)
{
    if (error != FeedError::Network) {
        // A network failure is retried at the next start; anything else
        // waits for the next daily check.
        settings_.setLastCheck(QDateTime::currentDateTimeUtc());
    }
    const std::optional<Version> current = runningVersion();
    if (error != FeedError::None || !release || !current) {
        qCInfo(lcKetupaApp) << "Update check did not complete:" << message;
        if (mode == Mode::Interactive && error == FeedError::NotFound) {
            showNoPublishedRelease(window_);
        } else if (mode == Mode::Interactive) {
            showUpdateError(window_, QCoreApplication::translate("UpdateController", "Could not check for updates"), message);
        }
        return;
    }
    const std::optional<PackageKind> kind =
        package_ ? std::optional<PackageKind>(package_->kind) : std::nullopt;
    const ReleaseEvaluation evaluation = evaluateRelease(*release, *current, kind);
    if (evaluation.comparison == ReleaseComparison::UpToDate) {
        if (mode == Mode::Interactive) {
            bool automaticChecks = settings_.automaticChecks();
            showUpToDate(window_, package_.has_value(), &automaticChecks);
            settings_.setAutomaticChecks(automaticChecks);
        }
        return;
    }
    if (mode == Mode::Automatic && settings_.skippedVersion() == release->version.toString()) {
        return;
    }
    offer(*evaluation.offer, evaluation.comparison == ReleaseComparison::Newer);
}

void UpdateController::forceUpdate(const Version &version)
{
    if (!package_) {
        fail(QCoreApplication::translate("UpdateController", "This copy of KetupaView cannot update itself."));
        return;
    }
    qCInfo(lcKetupaApp) << "Forced update to version" << version.toString();
    busy_ = true;
    cancelRequested_ = false;
    showProgress(QCoreApplication::translate("UpdateController", "Preparing the update…"));
    client_->fetchRelease(version, [this, version](std::optional<ReleaseInfo> release,
                                                   FeedError error, const QString &message) {
        if (cancelRequested_ || error == FeedError::Cancelled) {
            closeProgress();
            return;
        }
        if (error == FeedError::NotFound || (release && release->version != version)) {
            fail(QCoreApplication::translate("UpdateController", "KetupaView %1 is not available for download.")
                     .arg(version.toString()));
            return;
        }
        if (!release) {
            fail(message);
            return;
        }
        const std::optional<UpdateOffer> found = packageOffer(*release, package_->kind);
        if (!found) {
            fail(QCoreApplication::translate("UpdateController", "The release of KetupaView %1 has no file for this package.")
                     .arg(version.toString()));
            return;
        }
        if (package_->replacesItself()) {
            install(*found);
            return;
        }
        closeProgress();
        offer(*found, true);
    });
}

void UpdateController::offer(const UpdateOffer &offer, bool canInstall)
{
    bool automaticChecks = settings_.automaticChecks();
    OfferOptions options;
    options.canInstall = canInstall && package_.has_value();
    options.needsAdministrator = package_ && package_->allUsers;
    options.showAutomaticChecks = package_.has_value();
    const bool showCommands = canInstall && package_ && !package_->replacesItself();
    const OfferChoice choice =
        showCommands
            ? askAboutFlatpakUpdate(window_, offer, package_->allUsers, &automaticChecks)
            : askAboutUpdate(window_, offer, options, &automaticChecks);
    if (package_) {
        settings_.setAutomaticChecks(automaticChecks);
    }
    switch (choice) {
    case OfferChoice::Install:
        install(offer);
        break;
    case OfferChoice::OpenDownloadPage:
        QDesktopServices::openUrl(DownloadPageUrl);
        break;
    case OfferChoice::SkipVersion:
        settings_.setSkippedVersion(offer.release.version.toString());
        break;
    case OfferChoice::Later:
        break;
    }
}

void UpdateController::install(const UpdateOffer &offer)
{
    QString error;
    if (!package_ || !canApplyUpdate(*package_, &error)) {
        fail(error);
        return;
    }
    busy_ = true;
    cancelRequested_ = false;
    showProgress(QCoreApplication::translate("UpdateController", "Preparing the update…"));
    if (!offer.checksums) {
        if (const std::optional<QString> sha256 = expectedPackageSha256(offer, {}, &error)) {
            download(offer, *sha256);
        } else {
            fail(error);
        }
        return;
    }
    client_->fetchText(*offer.checksums, MaximumChecksumsBytes,
                       [this, offer](const QByteArray &text, const QString &message) {
        if (cancelRequested_) {
            closeProgress();
            return;
        }
        if (!message.isEmpty()) {
            fail(message);
            return;
        }
        QString error;
        if (const std::optional<QString> sha256 = expectedPackageSha256(offer, text, &error)) {
            download(offer, *sha256);
        } else {
            fail(error);
        }
    });
}

void UpdateController::download(const UpdateOffer &offer, const QString &expectedSha256)
{
    const QString staged = stagingPath(*package_, offer.release.version);
    showProgress(QCoreApplication::translate("UpdateController", "Downloading KetupaView %1…").arg(offer.release.version.toString()));
    client_->download(
        offer.package, staged, expectedSha256,
        [this](qint64 received, qint64 total) {
            if (progress_ && total > 0) {
                progress_->setValue(static_cast<int>(received * 100 / total));
            }
        },
        [this, offer, staged](FeedError error, const QString &message) {
            if (cancelRequested_ || error == FeedError::Cancelled) {
                closeProgress();
                return;
            }
            if (error != FeedError::None) {
                fail(message);
                return;
            }
            apply(offer, staged);
        });
}

void UpdateController::apply(const UpdateOffer &offer, const QString &stagedPath)
{
    if (package_->kind == PackageKind::WindowsInstaller) {
        closeProgress();
        applyWindowsInstaller(offer.release.version.toString(), stagedPath, true);
    } else {
        applyAppImage(offer, stagedPath);
    }
}

void UpdateController::applyWindowsInstaller(const QString &toVersion,
                                             const QString &installerPath, bool silent)
{
    const QString logPath = QFileInfo(installerPath).dir().filePath(WindowsInstallerLogName);
    settings_.setPendingUpdate({QCoreApplication::applicationVersion(), toVersion, installerPath,
                                logPath, QDateTime::currentDateTimeUtc()});
    const QStringList arguments = windowsInstallerArguments(
        *package_, silent, QCoreApplication::applicationFilePath(), logPath);
    // The installer refuses to run while a KetupaView process holds its
    // mutex; it waits for this process to exit instead.
    if (!platform::handOverToInstaller()) {
        settings_.clearPendingUpdate();
        fail(QCoreApplication::translate("UpdateController", "Close the other KetupaView windows, then try again."));
        return;
    }
    QString error;
    if (!startWindowsInstaller(installerPath, arguments, &error)) {
        platform::takeBackFromInstaller();
        settings_.clearPendingUpdate();
        fail(error);
        return;
    }
    qCInfo(lcKetupaApp) << "Started the installer for version" << toVersion;
    busy_ = false;
    callbacks_.closeApplication();
}

void UpdateController::applyAppImage(const UpdateOffer &offer, const QString &stagedPath)
{
    showProgress(QCoreApplication::translate("UpdateController", "Checking the new version…"));
    if (progress_) {
        progress_->setCancelButton(nullptr);
    }
    const QString target = package_->targetPath;
    const Version version = offer.release.version;
    verifyAndReplaceAppImage(stagedPath, target, version, this,
                             [this, target, version](const QString &error) {
        if (!error.isEmpty()) {
            fail(error);
            return;
        }
        closeProgress();
        busy_ = false;
        settings_.setPendingUpdate({QCoreApplication::applicationVersion(), version.toString(),
                                    {}, {}, QDateTime::currentDateTimeUtc()});
        qCInfo(lcKetupaApp) << "Replaced the AppImage with version" << version.toString();
        // Start the new version only after this one has saved its state.
        connect(qApp, &QCoreApplication::aboutToQuit, this, [target] {
            if (!startAppImage(target)) {
                qCWarning(lcKetupaApp) << "Could not start the updated AppImage";
            }
        });
        callbacks_.closeApplication();
    });
}

void UpdateController::fail(const QString &message)
{
    closeProgress();
    busy_ = false;
    qCWarning(lcKetupaApp) << "Update failed:" << message;
    showUpdateError(window_, QCoreApplication::translate("UpdateController", "Update failed"), message);
}

void UpdateController::showProgress(const QString &label)
{
    if (!progress_) {
        progress_ = new QProgressDialog(window_);
        progress_->setObjectName(QStringLiteral("updateProgressDialog"));
        progress_->setWindowTitle(QCoreApplication::translate("UpdateController", "Updating KetupaView"));
        progress_->setRange(0, 100);
        progress_->setMinimumDuration(0);
        progress_->setAutoClose(false);
        progress_->setAutoReset(false);
        progress_->setWindowModality(Qt::WindowModal);
        connect(progress_, &QProgressDialog::canceled, this, [this] {
            cancelRequested_ = true;
            client_->cancel();
        });
    }
    progress_->setLabelText(label);
    progress_->show();
}

void UpdateController::closeProgress()
{
    busy_ = false;
    if (QProgressDialog *dialog = progress_) {
        progress_ = nullptr;
        dialog->disconnect(this);
        dialog->hide();
        dialog->deleteLater();
    }
}

} // namespace ketupaview::update
