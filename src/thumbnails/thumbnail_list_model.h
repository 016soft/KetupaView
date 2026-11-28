#pragma once

#include "image/page_formats.h"

#include <ketupaview/core/image_sequence.h>

#include <QAbstractListModel>
#include <QCache>
#include <QIcon>
#include <QImage>
#include <QList>
#include <QSet>

#include <memory>
#include <vector>

namespace ketupaview::ui {

// The overview's pages: one row per page of the current folder or archive,
// with its file name and, once ThumbnailGenerator delivered it, its
// thumbnail. Thumbnails are kept in memory up to a budget (the ones shown
// longest ago are dropped and read again from the disk cache when needed).
// Video pages show a video placeholder, unreadable pages an error one.
class ThumbnailListModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role { StateRole = Qt::UserRole + 1 };
    enum class State { Waiting, Ready, Video, Failed };

    explicit ThumbnailListModel(QObject *parent = nullptr);

    void setPages(std::shared_ptr<const std::vector<ImageReference>> pages,
                  const PageFormats &formats, quint64 generation);
    void setPlaceholders(QIcon waiting, QIcon video, QIcon failed);
    [[nodiscard]] const std::shared_ptr<const std::vector<ImageReference>> &pages() const noexcept
    {
        return pages_;
    }

    // Of `rows`, the ones that still need a thumbnail, in the same order;
    // they are then expected (thumbnailReady accepts only expected rows).
    [[nodiscard]] QList<int> expect(const QList<int> &rows);
    void thumbnailReady(quint64 generation, int row, const QImage &image);

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;

private:
    [[nodiscard]] State state(int row) const;

    std::shared_ptr<const std::vector<ImageReference>> pages_;
    std::vector<bool> video_;
    quint64 generation_ = 0;
    QSet<int> expected_;
    QSet<int> failed_;
    // Cost in KiB.
    mutable QCache<int, QIcon> thumbnails_;
    QIcon waiting_;
    QIcon videoIcon_;
    QIcon failedIcon_;
};

} // namespace ketupaview::ui
