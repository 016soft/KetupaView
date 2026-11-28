#pragma once

#include <ketupaview/core/file_name_case.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ketupaview {

struct ImageReference final {
    // For filesystem pages, containerPath is the image path and entryPath is empty.
    // For archive pages, containerPath is the archive path and entryPath is the member path.
    std::string containerPath;
    std::string entryPath;
    std::int64_t fileSizeBytes = -1;
    std::int64_t modifiedTimeSeconds = -1;
    // Revision of the filesystem object from which pixels are decoded: the image
    // file itself, or the outer archive for an archive member. This is not part
    // of cacheKey(), which remains the stable source/page identity.
    std::int64_t sourceSizeBytes = -1;
    std::int64_t sourceModifiedTimeMs = -1;
    // Physical ZIP central-directory index and revision from the listing. These
    // remain immutable when a worker refreshes the current source revision.
    std::int64_t zipCentralDirectoryIndex = -1;
    std::int64_t zipListingArchiveSizeBytes = -1;
    std::int64_t zipListingArchiveModifiedTimeMs = -1;
    std::int64_t zipCrc32 = -1;

    [[nodiscard]] bool isArchiveEntry() const noexcept { return !entryPath.empty(); }
    [[nodiscard]] std::string cacheKey() const;
    friend bool operator==(const ImageReference &left, const ImageReference &right) noexcept
    {
        return left.containerPath == right.containerPath && left.entryPath == right.entryPath;
    }
};

class ImageSequence final {
public:
    void setFiles(std::vector<std::string> files, const std::string &currentFile);
    // The current page is matched exactly first; with FileNameCase::Insensitive a
    // filesystem path differing only in case (e.g. typed on Windows) also matches.
    void setPages(std::vector<ImageReference> pages, const ImageReference &currentPage,
                  FileNameCase fileNameCase = PlatformFileNameCase);
    void setPages(std::shared_ptr<const std::vector<ImageReference>> pages,
                  const ImageReference &currentPage,
                  FileNameCase fileNameCase = PlatformFileNameCase);

    [[nodiscard]] bool hasCurrent() const noexcept;
    [[nodiscard]] bool select(std::size_t index) noexcept;
    [[nodiscard]] bool next(bool wrapAtBoundary = false);
    [[nodiscard]] bool previous(bool wrapAtBoundary = false);
    [[nodiscard]] const std::string &currentFile() const noexcept;
    [[nodiscard]] const ImageReference &currentPage() const noexcept;
    [[nodiscard]] std::size_t currentIndex() const noexcept;
    [[nodiscard]] std::size_t count() const noexcept;
    // The pages of the current folder or archive (shared, never changed in
    // place; a new collection replaces the pointer). Null before the first.
    [[nodiscard]] const std::shared_ptr<const std::vector<ImageReference>> &pages() const noexcept
    {
        return pages_;
    }

private:
    std::shared_ptr<const std::vector<ImageReference>> pages_;
    std::size_t currentIndex_ = 0;
};

} // namespace ketupaview
