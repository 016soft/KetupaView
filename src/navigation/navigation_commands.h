#pragma once

#include "../performance/navigation_performance.h"

#include "core/viewer_preferences.h"

#include <QCoreApplication>
#include <QObject>
#include <QString>

#include <cstddef>
#include <functional>

namespace ketupaview::ui {

class ImageNavigationController;

// The folder or archive page boundary preference that applies to the source
// on screen.
[[nodiscard]] NavigationBoundary pageBoundaryFor(const ViewerPreferences &preferences,
                                                 bool archiveSource) noexcept;

// The viewer's navigation commands: page steps, first and last page,
// collection steps and index jumps (seek bar, slideshow). Starts the trace
// operation of a command that came without one, applies the folder or
// archive page boundary preference, and announces a stop at the first or
// last page with a toast. ImageNavigationController does the navigation.
class NavigationCommands final : public QObject {
    Q_DECLARE_TR_FUNCTIONS(NavigationCommands)

public:
    struct Callbacks final {
        // Whether the page on screen is an archive entry.
        std::function<bool()> showingArchive;
        std::function<void(const QString &)> showToast;
        // A collection step ends a running slideshow.
        std::function<void()> stopSlideshow;
        // A collection step starts: name the collection when it opens.
        std::function<void(NavigationOperationId)> collectionOpening;
    };

    // `preferences` must outlive this object; it is read on each command.
    NavigationCommands(ImageNavigationController &navigation,
                       const ViewerPreferences &preferences, Callbacks callbacks,
                       QObject *parent = nullptr);

    void navigatePage(bool forward, NavigationOperationId operationId = 0);
    void navigateToBoundary(bool lastImage, NavigationOperationId operationId = 0,
                            const QString &input = QStringLiteral("unknown"));
    void navigateCollection(bool forward, NavigationOperationId operationId = 0,
                            const QString &input = QStringLiteral("unknown"));
    // Jumps to page `index` as a new traced command named `kind`.
    void navigateToIndex(std::size_t index, const QString &kind, const QString &input);

private:
    [[nodiscard]] NavigationBoundary pageBoundary() const;
    void announceBoundary(bool lastImage) const;

    ImageNavigationController &navigation_;
    const ViewerPreferences &preferences_;
    Callbacks callbacks_;
};

} // namespace ketupaview::ui
