#include <ketupaview/core/image_sequence.h>

#include <QString>

#include <algorithm>
#include <utility>

namespace ketupaview {

std::string ImageReference::cacheKey() const
{
    if (entryPath.empty()) {
        return containerPath;
    }
    std::string key;
    key.reserve(containerPath.size() + entryPath.size() + 2);
    key.push_back('\0');
    key.append(containerPath);
    key.push_back('\0');
    key.append(entryPath);
    return key;
}

void ImageSequence::setFiles(std::vector<std::string> files, const std::string &currentFile)
{
    std::vector<ImageReference> pages;
    pages.reserve(files.size());
    for (std::string &file : files) {
        pages.push_back({std::move(file), {}});
    }
    setPages(std::move(pages), ImageReference{currentFile, {}});
}

void ImageSequence::setPages(std::vector<ImageReference> pages, const ImageReference &currentPage,
                             FileNameCase fileNameCase)
{
    setPages(std::make_shared<const std::vector<ImageReference>>(std::move(pages)), currentPage,
             fileNameCase);
}

void ImageSequence::setPages(std::shared_ptr<const std::vector<ImageReference>> pages,
                             const ImageReference &currentPage, FileNameCase fileNameCase)
{
    pages_ = pages ? std::move(pages)
                   : std::make_shared<const std::vector<ImageReference>>();
    currentIndex_ = 0;

    auto current = std::find(pages_->begin(), pages_->end(), currentPage);
    if (current == pages_->end() && fileNameCase == FileNameCase::Insensitive) {
        // Archive member names stay case-sensitive; only the filesystem part
        // of the reference follows the platform's file-name rules.
        const QString wanted = QString::fromUtf8(currentPage.containerPath.data(),
            static_cast<qsizetype>(currentPage.containerPath.size()));
        current = std::find_if(pages_->begin(), pages_->end(), [&](const ImageReference &page) {
            return page.entryPath == currentPage.entryPath &&
                   QString::fromUtf8(page.containerPath.data(),
                                     static_cast<qsizetype>(page.containerPath.size()))
                           .compare(wanted, Qt::CaseInsensitive) == 0;
        });
    }
    if (current != pages_->end()) {
        currentIndex_ = static_cast<std::size_t>(std::distance(pages_->begin(), current));
    }
}

bool ImageSequence::hasCurrent() const noexcept
{
    return pages_ && !pages_->empty() && currentIndex_ < pages_->size();
}

bool ImageSequence::select(std::size_t index) noexcept
{
    if (!pages_ || index >= pages_->size()) {
        return false;
    }
    currentIndex_ = index;
    return true;
}

bool ImageSequence::next(bool wrapAtBoundary)
{
    if (!hasCurrent()) {
        return false;
    }
    if (currentIndex_ + 1 < pages_->size()) {
        ++currentIndex_;
        return true;
    }
    if (wrapAtBoundary) {
        currentIndex_ = 0;
        return true;
    }
    return false;
}

bool ImageSequence::previous(bool wrapAtBoundary)
{
    if (!hasCurrent()) {
        return false;
    }
    if (currentIndex_ > 0) {
        --currentIndex_;
        return true;
    }
    if (wrapAtBoundary) {
        currentIndex_ = pages_->size() - 1;
        return true;
    }
    return false;
}

const std::string &ImageSequence::currentFile() const noexcept
{
    static const std::string empty;
    return hasCurrent() ? (*pages_)[currentIndex_].containerPath : empty;
}

const ImageReference &ImageSequence::currentPage() const noexcept
{
    static const ImageReference empty;
    return hasCurrent() ? (*pages_)[currentIndex_] : empty;
}

std::size_t ImageSequence::currentIndex() const noexcept
{
    return hasCurrent() ? currentIndex_ : 0;
}

std::size_t ImageSequence::count() const noexcept
{
    return pages_ ? pages_->size() : 0;
}

} // namespace ketupaview
