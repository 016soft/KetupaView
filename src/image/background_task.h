#pragma once

#include "image_source_catalog.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QThreadPool>

#include <QtConcurrent/QtConcurrentRun>

#include <exception>
#include <utility>

namespace ketupaview::ui {

// Runs loader work on a QThreadPool and delivers the result to a completion on
// the context object's thread. A worker exception (e.g. std::bad_alloc for an
// oversized archive member) becomes an error result instead of being
// rethrown from QFutureWatcher::result() inside a GUI-thread slot, so every
// completion runs and request bookkeeping always drains.

// Translated description of a caught exception (defined in the .cpp so
// lupdate extracts the strings).
[[nodiscard]] QString backgroundTaskFailureMessage(std::exception_ptr error);

// Result carrying a failure: sets `error`, and for listing types marks the
// result unusable through `status` or `stable` when those members exist.
template <typename Result>
Result failedTaskResult(const QString &message)
{
    Result result{};
    if constexpr (requires { result.error = message; }) {
        result.error = message;
    }
    if constexpr (requires { result.status = CollectionDiscoveryResult::Status::CannotEnumerate; }) {
        result.status = CollectionDiscoveryResult::Status::CannotEnumerate;
    }
    if constexpr (requires { result.stable = false; }) {
        result.stable = false;
    }
    return result;
}

template <typename Result, typename Worker>
Result runGuarded(Worker &worker)
{
    try {
        return worker();
    } catch (...) {
        return failedTaskResult<Result>(backgroundTaskFailureMessage(std::current_exception()));
    }
}

// Starts worker on pool; completion(Result) runs on context's thread unless
// context was destroyed first.
template <typename Result, typename Worker, typename Completion>
void startBackgroundTask(QObject *context, QThreadPool &pool, Worker worker,
                         Completion completion)
{
    auto *watcher = new QFutureWatcher<Result>(context);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, context,
                     [watcher, completion = std::move(completion)]() mutable {
                         Result result = watcher->result();
                         watcher->deleteLater();
                         completion(std::move(result));
                     });
    watcher->setFuture(QtConcurrent::run(&pool, [worker = std::move(worker)]() mutable {
        return runGuarded<Result>(worker);
    }));
}

} // namespace ketupaview::ui
