#include "opengl_availability.h"

#include "mpv_diagnostics.h"

#include <ketupaview/core/log_categories.h>

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QSurfaceFormat>

namespace ketupaview::ui {
namespace {

OpenGlAvailability probe()
{
    if (qEnvironmentVariable("KETUPAVIEW_TEST_DISABLE_OPENGL") == QStringLiteral("1")) {
        return {false, QStringLiteral("disabled by KETUPAVIEW_TEST_DISABLE_OPENGL")};
    }
    qCInfo(lcKetupaVideo, "Checking OpenGL for video playback");
    QOpenGLContext context;
    context.setFormat(QSurfaceFormat::defaultFormat());
    if (!context.create()) {
        return {false, QStringLiteral("no OpenGL context could be created (no usable graphics "
                                      "driver, and no software OpenGL fallback)")};
    }
    QOffscreenSurface surface;
    surface.setFormat(context.format());
    surface.create();
    if (!surface.isValid() || !context.makeCurrent(&surface)) {
        return {false, QStringLiteral("the OpenGL context could not be made current")};
    }
    logCurrentOpenGlContext("OpenGL check");
    const QSurfaceFormat format = context.format();
    const int version = format.majorVersion() * 10 + format.minorVersion();
    const bool sufficient = context.isOpenGLES() ? version >= 20 : version >= 21;
    const QString details =
        QStringLiteral("OpenGL%1 %2.%3")
            .arg(context.isOpenGLES() ? QStringLiteral(" ES") : QString())
            .arg(format.majorVersion())
            .arg(format.minorVersion());
    context.doneCurrent();
    if (!sufficient) {
        return {false, details + QStringLiteral(" is too old; mpv needs OpenGL 2.1 or ES 2.0")};
    }
    return {true, details};
}

} // namespace

const OpenGlAvailability &openGlAvailability()
{
    static const OpenGlAvailability result = [] {
        OpenGlAvailability probed = probe();
        if (probed.usable) {
            qCInfo(lcKetupaVideo, "OpenGL is usable for video: %s",
                   qUtf8Printable(probed.details));
        } else {
            qCWarning(lcKetupaVideo, "OpenGL is not usable, video playback is disabled: %s",
                      qUtf8Printable(probed.details));
        }
        return probed;
    }();
    return result;
}

} // namespace ketupaview::ui
