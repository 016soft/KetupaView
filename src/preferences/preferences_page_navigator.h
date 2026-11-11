#pragma once

#include <QString>
#include <QWidget>

class QListWidget;
class QStackedWidget;

// The Preferences page switcher: a list of page names on the left and the
// selected page beside it. Pages are placed directly in the stack (not in
// scroll areas, which do not give wrapped labels their height-for-width), so
// notes grow with larger desktop fonts. All parts are standard Qt widgets
// with the application style and palette, so Dark and Light share one
// structure.
class PreferencesPageNavigator final : public QWidget {
    Q_OBJECT

public:
    explicit PreferencesPageNavigator(QWidget *parent = nullptr);

    // Adds `page` under `title`; returns its index.
    int addPage(QWidget *page, const QString &title);
    [[nodiscard]] int count() const;
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] int indexOf(const QWidget *page) const;
    [[nodiscard]] QWidget *page(int index) const;
    [[nodiscard]] QString pageTitle(int index) const;
    void setCurrentIndex(int index);
    void setCurrentPage(QWidget *page);

    [[nodiscard]] QListWidget *pageList() const noexcept;
    [[nodiscard]] QStackedWidget *pageStack() const noexcept;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void fitListToTitles();

    QListWidget *list_ = nullptr;
    QStackedWidget *stack_ = nullptr;
};
