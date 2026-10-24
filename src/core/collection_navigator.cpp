#include <ketupaview/core/collection_navigator.h>

#include <ketupaview/core/natural_order.h>

#include <QString>
#include <QDir>

#include <algorithm>
#include <utility>

namespace ketupaview {
namespace {

QString normalizedLocation(const std::string &value)
{
    QString path = QDir::cleanPath(QDir::fromNativeSeparators(
        QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()))));
#if defined(Q_OS_WIN)
    path = path.toCaseFolded();
#endif
    return path;
}

} // namespace

void CollectionNavigator::setCollections(std::vector<ImageCollection> collections,
                                          const std::string &currentLocation)
{
    const auto asQString = [](const std::string &value) {
        return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
    };
    std::sort(collections.begin(), collections.end(), [&](const auto &left, const auto &right) {
        const int nameOrder = compareNaturalNames(asQString(left.displayName),
                                                  asQString(right.displayName));
        if (nameOrder != 0) {
            return nameOrder < 0;
        }
        return left.location < right.location;
    });

    collections_ = std::move(collections);
    currentIndex_ = collections_.size();
    hasCurrent_ = false;
    const QString normalizedCurrent = normalizedLocation(currentLocation);
    const auto current = std::find_if(collections_.begin(), collections_.end(),
                                      [&](const ImageCollection &collection) {
                                          return normalizedLocation(collection.location) ==
                                                 normalizedCurrent;
                                      });
    if (current != collections_.end()) {
        currentIndex_ = static_cast<std::size_t>(std::distance(collections_.begin(), current));
        hasCurrent_ = true;
    }
}

std::optional<std::size_t> CollectionNavigator::adjacentIndex(
    std::size_t from, bool forward, std::size_t distance) const noexcept
{
    if (collections_.empty() || from >= collections_.size() || distance == 0) {
        return std::nullopt;
    }
    if (boundaryBehavior_ == CollectionBoundaryBehavior::Wrap) {
        const std::size_t offset = distance % collections_.size();
        if (offset == 0) {
            return std::nullopt;
        }
        return forward ? (from + offset) % collections_.size()
                       : (from + collections_.size() - offset) % collections_.size();
    }
    if (forward) {
        if (distance > collections_.size() - 1 - from) {
            return std::nullopt;
        }
        return from + distance;
    }
    if (distance > from) {
        return std::nullopt;
    }
    return from - distance;
}

const ImageCollection *CollectionNavigator::at(std::size_t index) const noexcept
{
    return index < collections_.size() ? &collections_[index] : nullptr;
}

bool CollectionNavigator::select(std::size_t index) noexcept
{
    if (index >= collections_.size()) {
        return false;
    }
    currentIndex_ = index;
    hasCurrent_ = true;
    return true;
}

bool CollectionNavigator::next()
{
    if (!hasCurrent_) {
        return false;
    }
    const auto index = adjacentIndex(currentIndex_, true);
    return index && select(*index);
}

bool CollectionNavigator::previous()
{
    if (!hasCurrent_) {
        return false;
    }
    const auto index = adjacentIndex(currentIndex_, false);
    return index && select(*index);
}

void CollectionNavigator::setBoundaryBehavior(CollectionBoundaryBehavior behavior) noexcept
{
    boundaryBehavior_ = behavior;
}

const ImageCollection *CollectionNavigator::current() const noexcept
{
    return !hasCurrent_ || collections_.empty() || currentIndex_ >= collections_.size()
               ? nullptr
               : &collections_[currentIndex_];
}

std::size_t CollectionNavigator::currentIndex() const noexcept
{
    return hasCurrent_ ? currentIndex_ : collections_.size();
}

std::size_t CollectionNavigator::count() const noexcept
{
    return collections_.size();
}

bool CollectionNavigator::hasCurrent() const noexcept
{
    return current() != nullptr;
}

} // namespace ketupaview
