#include <ketupaview/core/cancellation.h>

#include <utility>

namespace ketupaview {
namespace {

// The scope keeps the flag alive, so a raw pointer is enough here.
std::atomic<bool> *&currentFlag() noexcept
{
    thread_local std::atomic<bool> *flag = nullptr;
    return flag;
}

} // namespace

CancellationFlag makeCancellationFlag()
{
    return std::make_shared<std::atomic<bool>>(false);
}

CancellationScope::CancellationScope(CancellationFlag flag) noexcept
    : flag_(std::move(flag))
    , previous_(currentFlag())
{
    currentFlag() = flag_.get();
}

CancellationScope::~CancellationScope()
{
    currentFlag() = previous_;
}

bool cancellationRequested() noexcept
{
    const std::atomic<bool> *flag = currentFlag();
    return flag != nullptr && flag->load(std::memory_order_acquire);
}

} // namespace ketupaview
