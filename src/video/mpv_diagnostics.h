#pragma once

#include <QElapsedTimer>
#include <QString>

struct mpv_event_log_message;
class QOpenGLContext;

namespace ketupaview::ui {

// Diagnostic logging for the embedded mpv player (category ketupaview.video,
// mpv's own messages under ketupaview.mpv). Nothing here runs per frame.

// The mpv message level to request with mpv_request_log_messages for the
// current KetupaView log level: "v" at Debug, otherwise "info".
[[nodiscard]] const char *mpvLogRequestLevel();

// Logs a failed (negative) libmpv result with mpv's error text, and a
// successful one at debug level. Returns the result for chaining.
int logMpvResult(const char *operation, int result);

// Text for mpv_end_file_reason values ("eof", "stop", "error", ...).
[[nodiscard]] QString mpvEndFileReasonName(int reason);

// A media description without the file's path or name: "mp4, 1.2 MiB".
[[nodiscard]] QString describeMediaForLog(const QString &fileName, qint64 byteCount);

// Logs the current context's OpenGL version, profile, renderer and vendor.
void logCurrentOpenGlContext(const char *purpose);

// Forwards MPV_EVENT_LOG_MESSAGE entries to the log. A broken file can make
// mpv repeat a warning for every frame, so at most MaximumPerSecond lines
// are written per second and the number dropped is reported. The path in
// mpv's "Playing: <path>" line is not logged.
class MpvLogForwarder final {
public:
    static constexpr int MaximumPerSecond = 40;
    void forward(const mpv_event_log_message &message);

private:
    QElapsedTimer window_;
    int written_ = 0;
    int suppressed_ = 0;
};

} // namespace ketupaview::ui
