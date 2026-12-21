#include "integration_task_runner.h"

#include "integration_manager.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QThreadPool>

#include <QtConcurrent/QtConcurrentRun>

#include <utility>

namespace ketupaview::platform {
namespace {

// Runs integration work one operation at a time, in the order it was
// started, across all runners: the files and registry keys are shared, and an
// apply left running by a closed dialog must finish before a new dialog reads
// the state. (A mutex on the global pool did not keep that order: a later
// read could take the lock first.) The application waits for it on exit, so
// an apply is never cut off halfway.
QThreadPool &integrationQueue()
{
    static QThreadPool *const pool = [] {
        auto *queue = new QThreadPool;
        queue->setMaxThreadCount(1);
        qAddPostRoutine([] { integrationQueue().waitForDone(); });
        return queue;
    }();
    return *pool;
}

} // namespace

IntegrationTaskRunner::IntegrationTaskRunner(IntegrationOptions options, QObject *parent)
    : QObject(parent)
    , options_(std::move(options))
{
    // QCoreApplication's cached path is not meant to be filled concurrently;
    // resolve it here, on the owner's thread. The worker detects the rest.
    if (options_.executablePath.isEmpty()) {
        options_.executablePath = QCoreApplication::applicationFilePath();
    }
}

IntegrationTaskRunner::~IntegrationTaskRunner()
{
    // Do not wait for a running operation: it only uses its own copies, and
    // waiting here would bring back the GUI freeze this class avoids.
    delete watcher_;
}

bool IntegrationTaskRunner::inspect()
{
    return start(false, {});
}

bool IntegrationTaskRunner::apply(QVector<IntegrationRequest> requests)
{
    return start(true, std::move(requests));
}

bool IntegrationTaskRunner::start(bool applyRequests, QVector<IntegrationRequest> requests)
{
    if (busy_) {
        return false;
    }
    busy_ = true;
    if (watcher_ == nullptr) {
        watcher_ = new QFutureWatcher<Outcome>(this);
        connect(watcher_, &QFutureWatcher<Outcome>::finished, this,
                &IntegrationTaskRunner::deliver);
    }
    watcher_->setFuture(QtConcurrent::run(&integrationQueue(),
        [options = options_, applyRequests, requests = std::move(requests)] {
            const IntegrationManager manager(options);
            Outcome outcome;
            outcome.applied = applyRequests;
            if (applyRequests) {
                outcome.results = manager.apply(requests);
                outcome.desktopFileId = manager.desktopFileId();
            }
            outcome.states = manager.inspect();
            return outcome;
        }));
    return true;
}

void IntegrationTaskRunner::deliver()
{
    const Outcome outcome = watcher_->result();
    busy_ = false;
    if (outcome.applied) {
        emit applied(outcome.results, outcome.states, outcome.desktopFileId);
    } else {
        emit inspected(outcome.states);
    }
}

} // namespace ketupaview::platform
