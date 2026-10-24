#pragma once

#include <QString>

#include <cstddef>
#include <optional>

namespace ketupaview::ui {

class CollectionPositionStore final {
public:
    void setDirectory(QString directory);

    [[nodiscard]] std::optional<std::size_t> read(
        const QString &collectionPath, std::size_t totalPages) const;
    [[nodiscard]] bool write(const QString &collectionPath, std::size_t lastPageIndex,
                             std::size_t totalPages) const;

private:
    [[nodiscard]] QString stateFilePath(const QString &collectionPath) const;

    QString directory_;
};

} // namespace ketupaview::ui
