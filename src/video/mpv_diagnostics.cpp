#include "mpv_diagnostics.h"

#include "mpv_library.h"

#include <ketupaview/core/application_log.h>
#include <ketupaview/core/log_categories.h>

#include <mpv/client.h>

#include <QByteArray>
#include <QFileInfo>
#include <QLocale>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>

#include <cstring>

namespace ketupaview::ui {

const char *mpvLogRequestLevel()
{
    return ketupaview::ApplicationLog::writes(ketupaview::LogLevel::Debug) ? "v" : "info";
}

int logMpvResult(const char *operation, int result)
{
    if (result < 0) {
        qCWarning(lcKetupaVideo, "%s failed: %s (%d)", operation, mpv().errorString(result),
                  result);
    } else {
        qCDebug(lcKetupaVideo, "%s: ok", operation);
    }
    return result;
}

QString mpvEndFileReasonName(int reason)
{
    switch (reason) {
    case MPV_END_FILE_REASON_EOF: return QStringLiteral("eof");
    case MPV_END_FILE_REASON_STOP: return QStringLiteral("stop");
    case MPV_END_FILE_REASON_QUIT: return QStringLiteral("quit");
    case MPV_END_FILE_REASON_ERROR: return QStringLiteral("error");
    case MPV_END_FILE_REASON_REDIRECT: return QStringLiteral("redirect");
    default: return QStringLiteral("reason %1").arg(reason);
    }
}

QString describeMediaForLog(const QString &fileName, qint64 byteCount)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    const QString size = byteCount >= 0 ? QLocale::c().formattedDataSize(byteCount)
                                        : QStringLiteral("unknown size");
    return QStringLiteral("%1, %2").arg(suffix.isEmpty() ? QStringLiteral("no extension") : suffix,
                                        size);
}

void logCurrentOpenGlContext(const char *purpose)
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    if (context == nullptr) {
        qCWarning(lcKetupaVideo, "%s: no current OpenGL context", purpose);
        return;
    }
    QOpenGLFunctions *functions = context->functions();
    const auto text = [functions](unsigned int name) {
        const auto *value = reinterpret_cast<const char *>(functions->glGetString(name));
        return value != nullptr ? QString::fromLatin1(value) : QStringLiteral("?");
    };
    const QSurfaceFormat format = context->format();
    qCInfo(lcKetupaVideo).noquote()
        << QStringLiteral("%1: OpenGL%2 %3.%4 (%5), renderer \"%6\", vendor \"%7\", version \"%8\"")
               .arg(QString::fromLatin1(purpose),
                    context->isOpenGLES() ? QStringLiteral(" ES") : QString())
               .arg(format.majorVersion())
               .arg(format.minorVersion())
               .arg(format.profile() == QSurfaceFormat::CoreProfile ? QStringLiteral("core")
                    : format.profile() == QSurfaceFormat::CompatibilityProfile
                        ? QStringLiteral("compatibility")
                        : QStringLiteral("no profile"),
                    text(GL_RENDERER), text(GL_VENDOR), text(GL_VERSION));
}

void MpvLogForwarder::forward(const mpv_event_log_message &message)
{
    if (!window_.isValid() || window_.hasExpired(1000)) {
        if (suppressed_ > 0) {
            qCWarning(lcKetupaMpv, "%d further mpv messages were not logged (rate limit)",
                      suppressed_);
        }
        window_.start();
        written_ = 0;
        suppressed_ = 0;
    }
    if (written_ >= MaximumPerSecond) {
        ++suppressed_;
        return;
    }
    ++written_;
    QByteArray text = QByteArray(message.text).trimmed();
    const char *prefix = message.prefix != nullptr ? message.prefix : "?";
    if (std::strcmp(prefix, "cplayer") == 0 && text.startsWith("Playing:")) {
        text = "Playing: (path not logged)";
    }
    // log_level is the numeric mpv_log_level; lower is more severe.
    const int level = message.log_level;
    if (level <= MPV_LOG_LEVEL_ERROR) {
        qCCritical(lcKetupaMpv, "[%s] %s: %s", prefix, message.level, text.constData());
    } else if (level <= MPV_LOG_LEVEL_WARN) {
        qCWarning(lcKetupaMpv, "[%s] %s: %s", prefix, message.level, text.constData());
    } else if (level <= MPV_LOG_LEVEL_INFO) {
        qCInfo(lcKetupaMpv, "[%s] %s: %s", prefix, message.level, text.constData());
    } else {
        qCDebug(lcKetupaMpv, "[%s] %s: %s", prefix, message.level, text.constData());
    }
}

} // namespace ketupaview::ui
