#pragma once

#include "integration_types.h"

#include <QObject>

template <typename T>
class QFutureWatcher;

namespace ketupaview::platform {

// Runs IntegrationManager::inspect/apply on a worker thread so that slow
// file systems (an NFS home), a hanging update-desktop-database or slow
// registry access never freeze the GUI. One operation at a time: a request
// while busy is refused (returns false), so the caller shows a busy state
// instead of queueing.
//
// The worker only uses copies (the options and requests); it never touches
// this object or any widget. Destroying the runner while work is running is
// therefore safe and does not wait: the result is dropped, and the operation
// finishes on its own. Operations from all runners run one at a time in the
// order they were started, so a Preferences dialog opened again reads the
// state after an earlier apply. The application waits for them on exit, so
// an apply is never cut off halfway; each step is bounded (the cache refresh
// helper by its timeouts).
class IntegrationTaskRunner final : public QObject {
    Q_OBJECT

public:
    explicit IntegrationTaskRunner(IntegrationOptions options = {}, QObject *parent = nullptr);
    ~IntegrationTaskRunner() override;

    [[nodiscard]] bool isBusy() const noexcept { return busy_; }

    // Reads the current state; inspected() follows on this object's thread.
    bool inspect();
    // Applies the requests, then re-reads the state; applied() follows with
    // the desktop entry that now represents this copy (desktopFileId()).
    bool apply(QVector<IntegrationRequest> requests);

signals:
    void inspected(const QVector<ketupaview::platform::IntegrationState> &states);
    void applied(const QVector<ketupaview::platform::IntegrationResult> &results,
                 const QVector<ketupaview::platform::IntegrationState> &states,
                 const QString &desktopFileId);

private:
    struct Outcome final {
        bool applied = false;
        QVector<IntegrationResult> results;
        QVector<IntegrationState> states;
        QString desktopFileId;
    };

    bool start(bool applyRequests, QVector<IntegrationRequest> requests);
    void deliver();

    IntegrationOptions options_;
    QFutureWatcher<Outcome> *watcher_ = nullptr;
    bool busy_ = false;
};

} // namespace ketupaview::platform
