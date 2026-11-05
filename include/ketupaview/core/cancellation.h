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
// outside any scope is never cancelled.
using CancellationFlag = std::shared_ptr<std::atomic<bool>>;

[[nodiscard]] CancellationFlag makeCancellationFlag();

class CancellationScope final {
public:
    explicit CancellationScope(CancellationFlag flag) noexcept;
    ~CancellationScope();

    CancellationScope(const CancellationScope &) = delete;
    CancellationScope &operator=(const CancellationScope &) = delete;

private:
    CancellationFlag flag_;
    std::atomic<bool> *previous_ = nullptr;
};

// True when the current thread's innermost scope has been cancelled.
[[nodiscard]] bool cancellationRequested() noexcept;

} // namespace ketupaview
