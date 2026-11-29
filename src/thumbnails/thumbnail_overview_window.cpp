#include "thumbnail_overview_window.h"

#include "thumbnail_list_model.h"

#include <QAction>
#include <QEvent>
#include <QKeyEvent>
#include <QListView>
#include <QPixmap>
#include <QScrollBar>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>

namespace ketupaview::ui {
namespace {

constexpr int IconEdge = 160;
// Gives the label below each thumbnail a line and some spacing.
constexpr int CellWidth = IconEdge + 28;
constexpr int CellHeight = IconEdge + 44;
// Coalesces scrolling and resizing before the wanted rows are reported.
constexpr int WantedRowsDelayMilliseconds = 40;

QIcon emptyIcon()
{
    QPixmap pixmap(IconEdge, IconEdge);
    pixmap.fill(Qt::transparent);
    return QIcon(pixmap);
}

} // namespace

ThumbnailOverviewWindow::ThumbnailOverviewWindow(ThumbnailListModel *model, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , model_(model)
{
    setObjectName(QStringLiteral("thumbnailOverview"));
    resize(960, 640);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    view_ = new QListView(this);
    view_->setObjectName(QStringLiteral("thumbnailView"));
    view_->setViewMode(QListView::IconMode);
    view_->setIconSize(QSize(IconEdge, IconEdge));
    view_->setGridSize(QSize(CellWidth, CellHeight));
    view_->setUniformItemSizes(true);
    view_->setResizeMode(QListView::Adjust);
    view_->setMovement(QListView::Static);
    view_->setWrapping(true);
    view_->setWordWrap(false);
    view_->setTextElideMode(Qt::ElideMiddle);
    view_->setSelectionMode(QAbstractItemView::SingleSelection);
    view_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view_->setModel(model_);
    view_->installEventFilter(this);
    view_->viewport()->installEventFilter(this);
    layout->addWidget(view_);
    model_->setPlaceholders(emptyIcon(), style()->standardIcon(QStyle::SP_MediaPlay),
                            style()->standardIcon(QStyle::SP_MessageBoxWarning));

    wantedRowsTimer_.setSingleShot(true);
    wantedRowsTimer_.setInterval(WantedRowsDelayMilliseconds);
    connect(&wantedRowsTimer_, &QTimer::timeout, this,
            &ThumbnailOverviewWindow::reportWantedRows);
    const auto scheduleWantedRows = [this] { wantedRowsTimer_.start(); };
    connect(view_->verticalScrollBar(), &QScrollBar::valueChanged, this, scheduleWantedRows);
    connect(model_, &QAbstractItemModel::modelReset, this, scheduleWantedRows);
    connect(view_, &QListView::clicked, this,
            [this](const QModelIndex &index) { Q_EMIT pageChosen(index.row()); });
    // The first click of a double click already chose the page.
    connect(view_, &QListView::doubleClicked, this, [this](const QModelIndex &index) {
        Q_EMIT pageChosen(index.row());
        close();
    });
    closeAction_ = new QAction(this);
    closeAction_->setShortcutContext(Qt::WindowShortcut);
    connect(closeAction_, &QAction::triggered, this, &QWidget::close);
    addAction(closeAction_);
    updateTitle();
}

void ThumbnailOverviewWindow::setCollectionName(const QString &name)
{
    collectionName_ = name;
    updateTitle();
}

void ThumbnailOverviewWindow::setCloseShortcuts(const QList<QKeySequence> &shortcuts)
{
    closeAction_->setShortcuts(shortcuts);
}

void ThumbnailOverviewWindow::setCurrentPage(int row)
{
    const QModelIndex index = model_->index(row);
    if (!index.isValid()) {
        view_->clearSelection();
        return;
    }
    if (view_->currentIndex() != index) {
        view_->setCurrentIndex(index);
    }
    if (!view_->viewport()->rect().contains(view_->visualRect(index))) {
        view_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    }
}

void ThumbnailOverviewWindow::updateTitle()
{
    setWindowTitle(collectionName_.isEmpty() ? tr("Thumbnails")
                                             : tr("Thumbnails – %1").arg(collectionName_));
}

void ThumbnailOverviewWindow::reportWantedRows()
{
    if (!isVisible()) {
        return;
    }
    const QRect visibleArea = view_->viewport()->rect();
    const int rows = model_->rowCount();
    // Rows are laid out in order, line by line, so the visible ones form one
    // range: find the first row not above the viewport, then walk on.
    int low = 0;
    int high = rows;
    while (low < high) {
        const int middle = low + (high - low) / 2;
        if (view_->visualRect(model_->index(middle)).bottom() < visibleArea.top()) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    int first = -1;
    int last = -1;
    for (int row = low; row < rows; ++row) {
        const QRect rect = view_->visualRect(model_->index(row));
        if (rect.top() > visibleArea.bottom()) {
            break;
        }
        if (rect.intersects(visibleArea)) {
            first = first < 0 ? row : first;
            last = row;
        }
    }
    QList<int> wanted;
    if (first >= 0) {
        const int screen = last - first + 1;
        for (int row = first; row <= last; ++row) {
            wanted.append(row);
        }
        for (int row = last + 1; row < std::min(rows, last + 1 + screen); ++row) {
            wanted.append(row);
        }
        for (int row = first - 1; row >= std::max(0, first - screen / 2); --row) {
            wanted.append(row);
        }
    }
    Q_EMIT wantedRowsChanged(wanted);
}

bool ThumbnailOverviewWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == view_->viewport() && event->type() == QEvent::Resize) {
        wantedRowsTimer_.start();
    } else if (watched == view_ && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
            view_->currentIndex().isValid()) {
            Q_EMIT pageChosen(view_->currentIndex().row());
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ThumbnailOverviewWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        updateTitle();
    }
}

void ThumbnailOverviewWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ThumbnailOverviewWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    wantedRowsTimer_.start();
}

void ThumbnailOverviewWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    wantedRowsTimer_.stop();
    Q_EMIT closed();
}

} // namespace ketupaview::ui
