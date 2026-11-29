#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>
#include <QTimer>
#include <QWidget>

class QAction;
class QListView;

namespace ketupaview::ui {

class ThumbnailListModel;

// The thumbnail overview: a separate window with a grid of the current
// folder's or archive's pages. A click (or Enter) on a thumbnail shows that
// page in the main window; the page shown there stays selected. A double
// click shows the page and closes the window. Esc, or the shortcut that
// opens the overview, closes it. It reports which rows are on screen, plus about a screen ahead
// and half a screen behind, so their thumbnails are made first.
class ThumbnailOverviewWindow final : public QWidget {
    Q_OBJECT

public:
    ThumbnailOverviewWindow(ThumbnailListModel *model, QWidget *parent);

    void setCollectionName(const QString &name);
    // Selects the page shown in the main window and scrolls to it when it
    // is not visible.
    void setCurrentPage(int row);
    // The shortcuts of the main window's Thumbnails command, which close the
    // window again.
    void setCloseShortcuts(const QList<QKeySequence> &shortcuts);
    [[nodiscard]] QListView *view() const noexcept { return view_; }

Q_SIGNALS:
    void pageChosen(int row);
    void wantedRowsChanged(const QList<int> &rows);
    // The window was closed (hidden; it is reused).
    void closed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void updateTitle();
    void reportWantedRows();

    ThumbnailListModel *model_ = nullptr;
    QListView *view_ = nullptr;
    QAction *closeAction_ = nullptr;
    QString collectionName_;
    QTimer wantedRowsTimer_;
};

} // namespace ketupaview::ui
