#include "page_formats.h"

#include <QFileInfo>
#include <QString>

namespace ketupaview::ui {

bool PageFormats::isVideo(const ImageReference &source) const
{
    if (videoExtensions.isEmpty()) {
        return false;
    }
    const std::string &path = source.isArchiveEntry() ? source.entryPath : source.containerPath;
    const QString suffix =
        QFileInfo(QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size())))
            .suffix()
            .toLower();
    return videoExtensions.contains(suffix);
}

bool PageFormats::sameSuffixes(const PageFormats &other) const
{
    return extensions == other.extensions && videoExtensions == other.videoExtensions;
}

} // namespace ketupaview::ui
