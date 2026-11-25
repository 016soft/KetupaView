#pragma once

// The updater's message boxes. They only ask and inform; UpdateController
// decides what happens next.

#include "update_release.h"
#include "update_settings.h"

#include <QString>
#include <QUrl>

class QWidget;

namespace ketupaview::update {

// The website's download page: it lists every package and how to install it.
inline const QUrl DownloadPageUrl(QStringLiteral("https://ketupaview.com/en/download/"));

enum class OfferChoice {
    Install,
    OpenDownloadPage,
    SkipVersion,
    Later,
};

struct OfferOptions final {
    // The package can replace itself; otherwise only the download page is offered.
    bool canInstall = false;
    // The installer will ask for administrator rights (all-users installation).
    bool needsAdministrator = false;
    // Show the "check automatically" box (only self-updating packages check).
    bool showAutomaticChecks = false;
};

[[nodiscard]] OfferChoice askAboutUpdate(QWidget *parent, const UpdateOffer &offer,
                                         const OfferOptions &options, bool *automaticChecks);

void showUpToDate(QWidget *parent, bool showAutomaticChecks, bool *automaticChecks);
void showNoPublishedRelease(QWidget *parent);
// An update could not be checked, downloaded or applied; offers the download page.
void showUpdateError(QWidget *parent, const QString &title, const QString &message);

enum class FailedUpdateChoice {
    RunInstaller,
    Close,
};

// The previous run started an update but this is still the old version.
[[nodiscard]] FailedUpdateChoice showFailedUpdate(QWidget *parent, const PendingUpdate &pending,
                                                  bool installerAvailable);

} // namespace ketupaview::update
