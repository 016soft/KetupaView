#pragma once

#include <atomic>
#include <memory>

namespace ketupaview {

// Cooperative cancellation for long-running background work (folder and
// archive listing, archive member reads). The owner of a worker pool keeps a
// CancellationFlag and sets it when the work is no longer wanted, e.g. on
// shutdown so its pools do not wait for a full listing. Each worker installs
// the flag with a CancellationScope, and long loops poll
// cancellationRequested() between items or blocks.
//
// The flag is thread-local, like the trace operation in NavigationPerformance,
// so listing and reading functions keep their signatures and code that runs
// outside any scope is never cancelled. Scopes nest: a worker can add a
// per-request flag inside its owner's shutdown scope, and setting either one
// cancels the work.
using CancellationFlag = std::shared_ptr<std::atomic<bool>>;

[[nodiscard]] CancellationFlag makeCancellationFlag();

class CancellationScope final {
public:
    explicit CancellationScope(CancellationFlag flag) noexcept;
    ~CancellationScope();

    CancellationScope(const CancellationScope &) = delete;
    CancellationScope &operator=(const CancellationScope &) = delete;

private:
    friend bool cancellationRequested() noexcept;

    CancellationFlag flag_;
    const CancellationScope *enclosing_ = nullptr;
};

// True when any scope active on the current thread has been cancelled.
[[nodiscard]] bool cancellationRequested() noexcept;

} // namespace ketupaview
