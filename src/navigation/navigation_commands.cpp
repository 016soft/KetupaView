#include "navigation_commands.h"

#include "image_navigation_controller.h"
#include "../performance/navigation_trace_session.h"

#include <utility>

namespace ketupaview::ui {

NavigationBoundary pageBoundaryFor(const ViewerPreferences &preferences,
                                   bool archiveSource) noexcept
{
    return archiveSource ? preferences.archivePageBoundary : preferences.folderPageBoundary;
}

NavigationCommands::NavigationCommands(ImageNavigationController &navigation,
                                       const ViewerPreferences &preferences,
                                       Callbacks callbacks, QObject *parent)
    : QObject(parent)
    , navigation_(navigation)
    , preferences_(preferences)
    , callbacks_(std::move(callbacks))
{
    // A page step that stops at the first or last page.
    navigation_.setBoundaryReachedCallback(
        [this](bool lastImage) { announceBoundary(lastImage); });
}

NavigationBoundary NavigationCommands::pageBoundary() const
{
    return pageBoundaryFor(preferences_,
                           callbacks_.showingArchive && callbacks_.showingArchive());
}

void NavigationCommands::announceBoundary(bool lastImage) const
{
    if (callbacks_.showToast) {
        callbacks_.showToast(lastImage ? tr("Last image") : tr("First image"));
    }
}

void NavigationCommands::navigatePage(bool forward, NavigationOperationId operationId)
{
    navigation_.navigatePage(forward, pageBoundary(), operationId);
}

void NavigationCommands::navigateToBoundary(bool lastImage, NavigationOperationId operationId,
                                            const QString &input)
{
    if (operationId == 0) {
        operationId = NavigationTraceSession::beginCommand(
            lastImage ? QStringLiteral("last_page") : QStringLiteral("first_page"), input);
    }
    const bool hasNavigationTarget =
        navigation_.sequence().hasCurrent() || navigation_.pageListingPending();
    const NavigationBoundary boundary = pageBoundary();
    navigation_.navigateToBoundary(lastImage, operationId);
    // With the Stop boundary, reaching the first or last page is announced
    // like a page step that stops there.
    if (hasNavigationTarget && !navigation_.navigationBusy() &&
        boundary == NavigationBoundary::Stop) {
        announceBoundary(lastImage);
    }
}

void NavigationCommands::navigateCollection(bool forward, NavigationOperationId operationId,
                                            const QString &input)
{
    if (callbacks_.stopSlideshow) {
        callbacks_.stopSlideshow();
    }
    if (operationId == 0) {
        operationId = NavigationTraceSession::beginCommand(
            forward ? QStringLiteral("next_collection") : QStringLiteral("previous_collection"),
            input);
    }
    // Performance diagnostics without a trace session still measure the step
    // (0 when neither is on).
    if (operationId == 0) {
        operationId = NavigationPerformance::beginOperation();
    }
    if (!navigation_.navigationBusy() && callbacks_.collectionOpening) {
        callbacks_.collectionOpening(operationId);
    }
    navigation_.setRememberCollectionPosition(preferences_.rememberCollectionPosition);
    navigation_.navigateCollection(forward, preferences_.rememberCollectionPosition,
                                   operationId);
}

void NavigationCommands::navigateToIndex(std::size_t index, const QString &kind,
                                         const QString &input)
{
    const NavigationOperationId operationId = NavigationTraceSession::beginCommand(kind, input);
    (void)navigation_.navigateToIndex(index, operationId);
}

} // namespace ketupaview::ui
