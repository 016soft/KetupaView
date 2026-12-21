// SourceSession::loading(): what the window's loading indicator shows while
// the user waits. A real image request names its image; a video page waiting
// for its first frame names the video; a page load wins over a starting
// video; list and collection waits have no name; when the wait ends the
// indicator goes idle. Each change reaches the indicator through the
// loadingChanged callback.
#include "main_window_smoke_tests.h"

#include "image/image_canvas.h"
#include "image/image_loading_controller.h"
#include "image/loading_activity.h"
#include "navigation/source_session.h"
#include "overlays/loading_indicator.h"
#include "window/viewer_text.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QImage>
#include <QTemporaryDir>

#include <QDebug>
#include <QScopeGuard>

namespace {

using ketupaview::ui::LoadingActivityKind;
using ketupaview::ui::SourceSession;


} // namespace

bool MainWindowSmokeTests::loadingStateSmokeTest(int *failedCheck)
{
    // The checks are numbered from 1; the first failure becomes the exit code
    // (the smoke executable is a GUI program on Windows, where its console
    // output does not reach CTest).
    int checkNumber = 0;
    int firstFailure = 0;
    const auto check = [&](bool condition, const char *message) {
        ++checkNumber;
        if (!condition && firstFailure == 0) {
            firstFailure = checkNumber;
        }
        qWarning().noquote() << (condition ? "PASS:" : "FAIL:") << checkNumber << message;
        return condition;
    };
    const auto reportFailure = qScopeGuard([&] {
        if (failedCheck != nullptr) {
            *failedCheck = firstFailure;
        }
    });
    // The indicator fills in its (elided) texts only once it appears after
    // its delay (ketupaview_loading_indicator_tests); here: busy or idle.
    const auto shows = [this](LoadingActivityKind kind, const QString &detail) {
        const SourceSession::Loading loading = sourceSession_->loading();
        const bool matches = loading.kind == kind && loading.detail == detail &&
                             loadingIndicator_->busy() == (kind != LoadingActivityKind::None);
        if (!matches) {
            qWarning().noquote() << "  seen: kind" << static_cast<int>(loading.kind)
                                 << "detail" << loading.detail << "indicator busy"
                                 << loadingIndicator_->busy();
        }
        return matches;
    };
    const auto waitUntilIdle = [this] {
        const QDeadlineTimer deadline(10000);
        while ((!canvas_->hasImage() ||
                sourceSession_->loading().kind != LoadingActivityKind::None) &&
               !deadline.hasExpired()) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
    };
    bool ok = check(shows(LoadingActivityKind::None, {}), "an empty window waits for nothing");

    QTemporaryDir directory;
    const QString imagePath = directory.filePath(QStringLiteral("waiting for this.png"));
    QImage image(32, 24, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    if (!directory.isValid() || !image.save(imagePath)) {
        return check(false, "the fixture image is written");
    }
    sourceSession_->openImage(imagePath, 0, QStringLiteral("smoke"), std::nullopt, {});
    ok &= check(sourceSession_->loading().kind != LoadingActivityKind::None &&
                    loadingIndicator_->busy(),
                "opening a source is a wait at once");
    waitUntilIdle();
    ok &= check(canvas_->hasImage() && shows(LoadingActivityKind::None, {}),
                "the indicator is idle once the image is shown");

    // A page request: the indicator names the image until it is shown. The
    // page is written after the folder was listed, so no prefetch or cache
    // holds it and the request has to wait for a decode.
    const QString pagePath = directory.filePath(QStringLiteral("next page.png"));
    if (!image.save(pagePath)) {
        return check(false, "the second fixture image is written");
    }
    ketupaview::ImageReference page;
    page.containerPath = pagePath.toStdString();
    sourceSession_->requestImage(page, true, 0);
    ok &= check(shows(LoadingActivityKind::Image, QStringLiteral("next page.png")),
                "a page request names the image it waits for");
    waitUntilIdle();
    ok &= check(shows(LoadingActivityKind::None, {}), "the page request's wait ends");

    // A video page waiting for its first frame (set as displayImage does).
    sourceSession_->startingVideoName_ = QStringLiteral("clip.mp4");
    sourceSession_->setVideoStarting(true);
    ok &= check(shows(LoadingActivityKind::Video, QStringLiteral("clip.mp4")),
                "a starting video names the video");

    // A page load started meanwhile wins over the starting video.
    ketupaview::ui::LoadingActivity &activity = imageLoadingController_->loadingActivity();
    activity.setImageLoading(true);
    ok &= check(shows(LoadingActivityKind::Image, QStringLiteral("next page.png")),
                "a page load wins over a starting video");
    activity.setImageLoading(true, true);
    ok &= check(shows(LoadingActivityKind::VideoExtraction, QStringLiteral("next page.png")),
                "extracting a video from an archive names the page");
    activity.setImageLoading(false);
    ok &= check(shows(LoadingActivityKind::Video, QStringLiteral("clip.mp4")),
                "the starting video shows again when the page load ends");
    sourceSession_->setVideoStarting(false);
    ok &= check(shows(LoadingActivityKind::None, {}), "the first frame ends the wait");

    // Waits that belong to no single page carry no name.
    activity.setPageListAwaited(true);
    ok &= check(shows(LoadingActivityKind::PageList, {}), "waiting for a page list has no name");
    activity.setPageListAwaited(false);
    activity.setCollectionNavigation(true);
    ok &= check(shows(LoadingActivityKind::Collection, {}),
                "opening the next collection has no name");
    activity.setCollectionNavigation(false);
    ok &= check(shows(LoadingActivityKind::None, {}), "every wait ended");
    return ok;
}
