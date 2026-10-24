#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace ketupaview {

enum class CollectionKind {
    Directory,
    Archive,
};

enum class CollectionBoundaryBehavior {
    Stop,
    Wrap,
};

struct ImageCollection final {
    std::string location;
    std::string displayName;
    CollectionKind kind = CollectionKind::Directory;
};

// Navigates peer image-containing folders and supported archives. Page/image
// navigation remains a separate ImageSequence.
class CollectionNavigator final {
public:
    void setCollections(std::vector<ImageCollection> collections,
                        const std::string &currentLocation);
    [[nodiscard]] std::optional<std::size_t> adjacentIndex(
        std::size_t from, bool forward, std::size_t distance = 1) const noexcept;
    [[nodiscard]] const ImageCollection *at(std::size_t index) const noexcept;
    [[nodiscard]] bool select(std::size_t index) noexcept;
    [[nodiscard]] bool next();
    [[nodiscard]] bool previous();
    void setBoundaryBehavior(CollectionBoundaryBehavior behavior) noexcept;

    [[nodiscard]] const ImageCollection *current() const noexcept;
    [[nodiscard]] std::size_t currentIndex() const noexcept;
    [[nodiscard]] std::size_t count() const noexcept;
    [[nodiscard]] bool hasCurrent() const noexcept;

private:
    std::vector<ImageCollection> collections_;
    std::size_t currentIndex_ = 0;
    bool hasCurrent_ = false;
    CollectionBoundaryBehavior boundaryBehavior_ = CollectionBoundaryBehavior::Stop;
};

} // namespace ketupaview
