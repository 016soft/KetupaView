#pragma once

#include <QLoggingCategory>

// KetupaView's logging categories. Their debug messages are off unless the
// log level is Debug (ApplicationLog enables "ketupaview.*.debug" then), so
// diagnostic detail never floods stderr in normal use.
Q_DECLARE_LOGGING_CATEGORY(lcKetupaApp)
Q_DECLARE_LOGGING_CATEGORY(lcKetupaVideo)
// Messages from libmpv itself (MPV_EVENT_LOG_MESSAGE).
Q_DECLARE_LOGGING_CATEGORY(lcKetupaMpv)
