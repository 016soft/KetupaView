#include <ketupaview/core/cancellation.h>

#include <utility>

namespace ketupaview {
namespace {

// Innermost scope of this thread. Scopes live on the stack and unwind in
// order, so raw pointers to the enclosing ones stay valid while in use.
const CancellationScope *&innermostScope() noexcept
{
    thread_local const CancellationScope *scope = nullptr;
    return scope;
}

} // namespace

CancellationFlag makeCancellationFlag()
{
    return std::make_shared<std::atomic<bool>>(false);
}

CancellationScope::CancellationScope(CancellationFlag flag) noexcept
    : flag_(std::move(flag))
    , enclosing_(innermostScope())
{
    innermostScope() = this;
}

CancellationScope::~CancellationScope()
{
    innermostScope() = enclosing_;
}

bool cancellationRequested() noexcept
{
    for (const CancellationScope *scope = innermostScope(); scope != nullptr;
         scope = scope->enclosing_) {
        if (scope->flag_ && scope->flag_->load(std::memory_order_acquire)) {
            return true;
        }
    }
    return false;
}

} // namespace ketupaview
