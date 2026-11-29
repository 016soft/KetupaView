#include "thumbnail_list_model.h"

#include <QFileInfo>
#include <QPixmap>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

// About 380 thumbnails of 256 x 256 pixels; far more than a screen shows.
constexpr int MemoryBudgetKiB = 96 * 1024;

QString pageName(const ImageReference &page)
{
    const std::string &path = page.isArchiveEntry() ? page.entryPath : page.containerPath;
    return QFileInfo(QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size())))
        .fileName();
}

} // namespace

ThumbnailListModel::ThumbnailListModel(QObject *parent)
    : QAbstractListModel(parent)
{
    thumbnails_.setMaxCost(MemoryBudgetKiB);
}

void ThumbnailListModel::setPages(std::shared_ptr<const std::vector<ImageReference>> pages,
                                  const PageFormats &formats, quint64 generation)
{
    beginResetModel();
    pages_ = std::move(pages);
    generation_ = generation;
    video_.clear();
    if (pages_) {
        video_.reserve(pages_->size());
        for (const ImageReference &page : *pages_) {
            video_.push_back(formats.isVideo(page));
        }
    }
    expected_.clear();
    failed_.clear();
    thumbnails_.clear();
    endResetModel();
}

void ThumbnailListModel::setPlaceholders(QIcon waiting, QIcon video, QIcon failed)
{
    waiting_ = std::move(waiting);
    videoIcon_ = std::move(video);
    failedIcon_ = std::move(failed);
}

QList<int> ThumbnailListModel::expect(const QList<int> &rows)
{
    QList<int> needed;
    expected_.clear();
    for (const int row : rows) {
        if (state(row) == State::Waiting) {
            needed.append(row);
            expected_.insert(row);
        }
    }
    return needed;
}

void ThumbnailListModel::thumbnailReady(quint64 generation, int row, const QImage &image)
{
    if (generation != generation_ || !expected_.remove(row)) {
        return;
    }
    if (image.isNull()) {
        failed_.insert(row);
    } else {
        const auto cost = static_cast<int>(std::max<qsizetype>(1, image.sizeInBytes() / 1024));
        thumbnails_.insert(row, new QIcon(QPixmap::fromImage(image)), cost);
    }
    const QModelIndex changed = index(row);
    Q_EMIT dataChanged(changed, changed, {Qt::DecorationRole, StateRole});
}

ThumbnailListModel::State ThumbnailListModel::state(int row) const
{
    if (!pages_ || row < 0 || row >= static_cast<int>(pages_->size())) {
        return State::Failed;
    }
    if (video_[static_cast<std::size_t>(row)]) {
        return State::Video;
    }
    if (failed_.contains(row)) {
        return State::Failed;
    }
    return thumbnails_.contains(row) ? State::Ready : State::Waiting;
}

int ThumbnailListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !pages_ ? 0 : static_cast<int>(pages_->size());
}

QVariant ThumbnailListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || !pages_ || index.row() >= static_cast<int>(pages_->size())) {
        return {};
    }
    const int row = index.row();
    switch (role) {
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return pageName((*pages_)[static_cast<std::size_t>(row)]);
    case Qt::DecorationRole:
        switch (state(row)) {
        case State::Ready: return *thumbnails_.object(row);
        case State::Video: return videoIcon_;
        case State::Failed: return failedIcon_;
        case State::Waiting: return waiting_;
        }
        return {};
    case StateRole:
        return static_cast<int>(state(row));
    default:
        return {};
    }
}

} // namespace ketupaview::ui
