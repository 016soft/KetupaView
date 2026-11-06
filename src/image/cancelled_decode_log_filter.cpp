#include "cancelled_decode_log_filter.h"

#include <ketupaview/core/cancellation.h>

#include <QByteArray>
#include <QtLogging>

#include <atomic>

namespace ketupaview::ui {
namespace {

std::atomic<QtMessageHandler> previousHandler{nullptr};

void filterCancelledDecodeMessages(QtMsgType type, const QMessageLogContext &context,
                                   const QString &message)
{
    if (type == QtWarningMsg && context.category != nullptr &&
        qstrcmp(context.category, "qt.gui.imageio.jpeg") == 0 &&
        ketupaview::cancellationRequested()) {
        return;
    }
    if (const QtMessageHandler previous = previousHandler.load()) {
        previous(type, context, message);
    }
}

} // namespace

void installCancelledDecodeLogFilter()
{
    static std::atomic<bool> installed{false};
    if (installed.exchange(true)) {
        return;
    }
    // Qt returns its default handler when no custom one was installed.
    previousHandler.store(qInstallMessageHandler(filterCancelledDecodeMessages));
}

} // namespace ketupaview::ui
