#include "cancellable_read_device.h"

#include "../performance/navigation_performance.h"
#include "../performance/storage_read_meter.h"

#include <ketupaview/core/cancellation.h>

namespace ketupaview::ui {

CancellableReadDevice::CancellableReadDevice(QIODevice *source, bool measureStorage)
    : source_(source)
    , measureStorage_(measureStorage)
{
}

bool CancellableReadDevice::isSequential() const
{
    return source_->isSequential();
}

qint64 CancellableReadDevice::size() const
{
    return source_->size();
}

bool CancellableReadDevice::seek(qint64 position)
{
    // QIODevice tracks the logical position and drops its read buffer; the
    // source must follow so the next readData continues from there.
    return QIODevice::seek(position) && source_->seek(position);
}

qint64 CancellableReadDevice::readData(char *data, qint64 maxSize)
{
    if (ketupaview::cancellationRequested()) {
        return -1;
    }
    if (!measureStorage_ || !StorageReadMeter::active()) {
        return source_->read(data, maxSize);
    }
    const qint64 started = NavigationPerformance::nowNs();
    const qint64 read = source_->read(data, maxSize);
    StorageReadMeter::add(NavigationPerformance::nowNs() - started, read);
    return read;
}

qint64 CancellableReadDevice::writeData(const char *, qint64)
{
    return -1;
}

} // namespace ketupaview::ui
