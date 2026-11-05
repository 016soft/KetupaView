#include "cancellable_read_device.h"

#include <ketupaview/core/cancellation.h>

namespace ketupaview::ui {

CancellableReadDevice::CancellableReadDevice(QIODevice *source)
    : source_(source)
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
    return source_->read(data, maxSize);
}

qint64 CancellableReadDevice::writeData(const char *, qint64)
{
    return -1;
}

} // namespace ketupaview::ui
