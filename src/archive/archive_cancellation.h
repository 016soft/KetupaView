#pragma once

#include <ketupaview/core/cancellation.h>

#include <QCoreApplication>
#include <QString>

namespace ketupaview::archive::detail {

// Error text for listing or reading stopped by cancellationRequested(),
// e.g. because the viewer is closing.
[[nodiscard]] inline QString cancelledArchiveError()
{
    return QCoreApplication::translate("ArchiveErrors", "Archive reading was cancelled");
}

} // namespace ketupaview::archive::detail
