#include "startup_diagnostics.h"

#include <ketupaview/core/application_log.h>
#include <ketupaview/core/log_categories.h>
#include <ketupaview/version.h>

#include <QDateTime>
#include <QGuiApplication>
#include <QStringList>
#include <QSysInfo>
#include <QTimeZone>

namespace ketupaview::ui {
namespace {

QString environmentSummary()
{
    // Only whether display variables are set, and the values of variables
    // that select Qt graphics and Qt Multimedia behavior; none of them hold
    // personal paths.
    QStringList parts;
    for (const char *name : {"XDG_SESSION_TYPE", "XDG_CURRENT_DESKTOP", "QT_QPA_PLATFORM",
                             "QT_OPENGL", "QT_XCB_GL_INTEGRATION", "LIBGL_ALWAYS_SOFTWARE",
                             "QT_MEDIA_BACKEND", "QT_FFMPEG_DECODING_HW_DEVICE_TYPES",
                             "QT_DISABLE_HW_TEXTURES_CONVERSION", "KETUPAVIEW_CXX_RUNTIME"}) {
        if (qEnvironmentVariableIsSet(name)) {
            parts.append(QStringLiteral("%1=%2").arg(QLatin1StringView(name),
                                                     qEnvironmentVariable(name)));
        }
    }
    for (const char *name : {"WAYLAND_DISPLAY", "DISPLAY", "APPIMAGE", "FLATPAK_ID", "SNAP"}) {
        if (qEnvironmentVariableIsSet(name)) {
            parts.append(QStringLiteral("%1 set").arg(QLatin1StringView(name)));
        }
    }
    return parts.isEmpty() ? QStringLiteral("(none)") : parts.join(QStringLiteral(", "));
}

} // namespace

void logStartupDiagnostics()
{
    const QDateTime now = QDateTime::currentDateTime();
    qCInfo(lcKetupaApp).noquote() << "==== KetupaView" << KETUPAVIEW_VERSION_STRING
                                  << "started; UTC offset"
                                  << now.timeZone().displayName(now, QTimeZone::OffsetName);
    qCInfo(lcKetupaApp).noquote()
        << QStringLiteral("Qt %1 (built with %2), platform %3")
               .arg(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR),
                    QGuiApplication::platformName());
    qCInfo(lcKetupaApp).noquote() << "OS" << QSysInfo::prettyProductName() << "kernel"
                                  << QSysInfo::kernelType() << QSysInfo::kernelVersion()
                                  << "CPU" << QSysInfo::currentCpuArchitecture();
    qCInfo(lcKetupaApp).noquote() << "Environment:" << environmentSummary();
}

} // namespace ketupaview::ui
