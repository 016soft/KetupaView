#include "video_formats.h"

#include <QFileInfo>
#include <QString>

namespace ketupaview::ui {

const QStringList &videoFileExtensions()
{
    static const QStringList extensions{
        QStringLiteral("mkv"),  QStringLiteral("mp4"),  QStringLiteral("m4v"),
        QStringLiteral("webm"), QStringLiteral("mov"),  QStringLiteral("avi"),
        QStringLiteral("wmv"),  QStringLiteral("flv"),  QStringLiteral("mpg"),
        QStringLiteral("mpeg"), QStringLiteral("ts"),   QStringLiteral("m2ts"),
        QStringLiteral("mts"),  QStringLiteral("ogv"),  QStringLiteral("3gp")};
    return extensions;
}

bool videoPlaybackAvailable() noexcept
{
#ifdef KETUPAVIEW_HAS_VIDEO
    return true;
#else
    return false;
#endif
}

bool hasVideoFileExtension(const ImageReference &source)
{
    const std::string &path = source.isArchiveEntry() ? source.entryPath : source.containerPath;
    const QString suffix =
        QFileInfo(QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size())))
            .suffix()
            .toLower();
    return videoFileExtensions().contains(suffix);
}

} // namespace ketupaview::ui
