#pragma once

#include <QString>
#include <QWidget>

class QListWidget;
class QStackedWidget;

// The Preferences page switcher: a list of page names on the left and the
// selected page beside it. Each page sits in a frameless scroll area, so a
// tall page or a long translation scrolls instead of making the dialog larger
// than a small screen. The scroll area keeps the page's height-for-width, so
// wrapped notes still grow with larger desktop fonts. All parts are standard
// Qt widgets with the application style and palette, so Dark and Light share
// one structure.
class PreferencesPageNavigator final : public QWidget {
    Q_OBJECT

public:
    explicit PreferencesPageNavigator(QWidget *parent = nullptr);

    // Adds `page`, already filled, under `title`; returns its index. Its form
    // layouts wrap long rows from then on.
    int addPage(QWidget *page, const QString &title);
    [[nodiscard]] int count() const;
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] int indexOf(const QWidget *page) const;
    // The page itself, not the scroll area around it.
    [[nodiscard]] QWidget *page(int index) const;
    [[nodiscard]] QString pageTitle(int index) const;
    void setCurrentIndex(int index);
    void setCurrentPage(QWidget *page);

    [[nodiscard]] QListWidget *pageList() const noexcept;
    [[nodiscard]] QStackedWidget *pageStack() const noexcept;

    // The size that shows the page list and every page without scrolling.
    [[nodiscard]] QSize unscrolledSizeHint() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void fitListToTitles();

    QListWidget *list_ = nullptr;
    QStackedWidget *stack_ = nullptr;
};
