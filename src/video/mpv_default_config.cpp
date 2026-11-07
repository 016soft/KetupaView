#include "mpv_default_config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <array>

// Q_INIT_RESOURCE must be used outside of any namespace.
static void initializeMpvDefaultResources()
{
    Q_INIT_RESOURCE(mpv_defaults);
}

namespace ketupaview::ui {

bool ensureDefaultMpvConfig(const QString &directory)
{
    initializeMpvDefaultResources();
    if (!QDir().mkpath(directory)) {
        qWarning("mpv: cannot create the configuration folder %s", qUtf8Printable(directory));
        return false;
    }
    bool ok = true;
    for (const char *name : std::array{"mpv.conf", "input.conf"}) {
        const QString target = QDir(directory).filePath(QString::fromLatin1(name));
        if (QFileInfo::exists(target)) {
            continue;
        }
        QFile source(QStringLiteral(":/mpv-defaults/%1").arg(QLatin1StringView(name)));
        QFile output(target);
        if (!source.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
            qWarning("mpv: cannot write %s", qUtf8Printable(target));
            ok = false;
            continue;
        }
        output.write(source.readAll());
    }
    return ok;
}

} // namespace ketupaview::ui
