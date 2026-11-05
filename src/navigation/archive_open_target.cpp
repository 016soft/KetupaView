#include "archive_open_target.h"

#include "../image/image_source_catalog.h"

#include <QCoreApplication>
#include <QDir>

#include <algorithm>

namespace ketupaview::ui {

ArchiveOpenTarget selectArchiveOpenTarget(const std::vector<ImageReference> &pages,
                                          const QString &requestedEntryPath,
                                          std::optional<std::size_t> requestedIndex,
                                          const std::function<ImageReference()> &preferredPage)
{
    ArchiveOpenTarget target;
    if (!requestedEntryPath.isEmpty()) {
        const QString normalizedEntry =
            QDir::cleanPath(QDir::fromNativeSeparators(requestedEntryPath));
        const auto found = std::find_if(pages.cbegin(), pages.cend(),
                                        [&normalizedEntry](const ImageReference &candidate) {
                                            return fromUtf8Path(candidate.entryPath) ==
                                                   normalizedEntry;
                                        });
        if (found == pages.cend()) {
            target.error = QCoreApplication::translate(
                               "MainWindow", "Could not find the requested image in archive: %1")
                               .arg(requestedEntryPath);
            return target;
        }
        target.page = *found;
        return target;
    }
    if (requestedIndex) {
        if (*requestedIndex >= pages.size()) {
            target.error = QCoreApplication::translate(
                               "MainWindow", "Archive image index is out of range: %1")
                               .arg(static_cast<qulonglong>(*requestedIndex));
            return target;
        }
        target.page = pages.at(*requestedIndex);
        return target;
    }
    if (preferredPage) {
        target.page = preferredPage();
    }
    return target;
}

} // namespace ketupaview::ui
