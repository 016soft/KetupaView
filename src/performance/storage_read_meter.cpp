#include "storage_read_meter.h"

#include "navigation_performance.h"

#include <algorithm>

namespace ketupaview::ui {
namespace {

thread_local StorageReadMeter::Scope *currentScope = nullptr;

} // namespace

StorageReadMeter::Scope::Scope(bool archiveMember) noexcept
    : previous_(currentScope)
    , archiveMember_(archiveMember)
{
    currentScope = this;
}

StorageReadMeter::Scope::~Scope()
{
    currentScope = previous_;
    if (bytes_ <= 0 || !NavigationPerformance::enabled()) {
        return;
    }
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();
    NavigationPerformance::duration(operationId, NavigationPerfStage::StorageRead,
                                    nanoseconds_, bytes_, true);
    NavigationPerformance::instant(operationId, NavigationPerfStage::StorageReadSource,
                                   archiveMember_ ? 1 : 0);
}

bool StorageReadMeter::active() noexcept
{
    return currentScope != nullptr;
}

void StorageReadMeter::add(qint64 nanoseconds, qint64 bytes) noexcept
{
    if (currentScope == nullptr) {
        return;
    }
    currentScope->nanoseconds_ += std::max<qint64>(0, nanoseconds);
    currentScope->bytes_ += std::max<qint64>(0, bytes);
}

} // namespace ketupaview::ui
