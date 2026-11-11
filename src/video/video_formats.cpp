#include "video_formats.h"

#include <QFileInfo>
#include <QString>

#include <atomic>

namespace ketupaview::ui {
namespace {

std::atomic<bool> playbackEnabled{true};

const QStringList &videoExtensions()
{
    static const QStringList extensions{
        QStringLiteral("mkv"),  QStringLiteral("mp4"),  QStringLiteral("m4v"),
        QStringLiteral("webm"), QStringLiteral("mov"),  QStringLiteral("avi"),
        QStringLiteral("wmv"),  QStringLiteral("flv"),  QStringLiteral("mpg"),
        QStringLiteral("mpeg"), QStringLiteral("ts"),   QStringLiteral("m2ts"),
        QStringLiteral("mts"),  QStringLiteral("ogv"),  QStringLiteral("3gp")};
    return extensions;
}

} // namespace

bool videoPlaybackAvailable() noexcept
{
#ifdef KETUPAVIEW_HAS_VIDEO
    return true;
#else
    return false;
#endif
}

void setVideoPlaybackEnabled(bool enabled) noexcept
{
    playbackEnabled.store(enabled, std::memory_order_relaxed);
}

bool videoPlaybackEnabled() noexcept
{
    return videoPlaybackAvailable() && playbackEnabled.load(std::memory_order_relaxed);
}

QStringList supportedVideoExtensions()
{
    return videoPlaybackEnabled() ? videoExtensions() : QStringList();
}

bool isVideoSource(const ImageReference &source)
{
    if (!videoPlaybackEnabled()) {
        return false;
    }
    const std::string &path = source.isArchiveEntry() ? source.entryPath : source.containerPath;
    const QString suffix =
        QFileInfo(QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size())))
            .suffix()
            .toLower();
    return videoExtensions().contains(suffix);
}

} // namespace ketupaview::ui
