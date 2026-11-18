#pragma once

#include "../performance/navigation_performance.h"

#include <ketupaview/core/image_sequence.h>

#include <QElapsedTimer>
#include <QObject>

#include <functional>
#include <optional>

class QTimer;

namespace ketupaview::ui {

// Decides when a page step (next/previous page, first/last, go to page)
// starts loading its page. Every step still moves the page counter at once,
// but while the user turns pages faster than they load (a spinning mouse
// wheel, a held key), the pages in between are not loaded: the newest step
// waits until the steps pause for the settle time, and only then is loaded.
// Waiting also stops the load of the page left behind and the prefetches, so
// the page the user stops on gets the storage to itself.
//
// A step starts at once when it is not part of fast page turning (it comes
// RapidStepMilliseconds or more after the previous one), or when its page is
// decoded already (showing it costs nothing). A page that is still being
// prefetched waits like any other: taking over its read would only cancel it
// again at the next step.
class PageStepScheduler final : public QObject {
public:
    struct Callbacks final {
        // Loads the page now.
        std::function<void(const ImageReference &, NavigationOperationId)> start;
        // The page is in the decoded cache.
        std::function<bool(const ImageReference &)> pageDecoded;
        // Stops the stale page load and the prefetches.
        std::function<void()> stopLoading;
    };

    // Steps closer together than this count as fast page turning.
    static constexpr int RapidStepMilliseconds = 250;

    explicit PageStepScheduler(Callbacks callbacks, QObject *parent = nullptr);

    // 0 loads every step at once.
    void setSettleMilliseconds(int milliseconds);
    void request(const ImageReference &page, NavigationOperationId operationId);
    // Drops a waiting step (another source is being opened); its command is
    // reported as replaced.
    void cancel();
    [[nodiscard]] bool waiting() const noexcept { return pending_.has_value(); }

private:
    struct PendingStep final {
        ImageReference page;
        NavigationOperationId operationId = 0;
        qint64 deferredAtNs = 0;
    };

    void startPending();

    Callbacks callbacks_;
    int settleMilliseconds_ = 0;
    QElapsedTimer sinceLastStep_;
    std::optional<PendingStep> pending_;
    QTimer *settleTimer_ = nullptr;
};

} // namespace ketupaview::ui
