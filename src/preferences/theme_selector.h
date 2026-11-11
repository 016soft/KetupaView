#pragma once

#include <QObject>
#include <QString>

class QComboBox;
class QFormLayout;
class QLabel;
class QPushButton;
class QWidget;

// Preferences row for the overlay theme (media controls, notifications, EXIF
// box, page counter): the theme list from the built-ins and theme.ini, buttons
// to edit and reload that file, and a status line with any problems in it.
// The controls go straight into the page's form (addToForm) rather than into
// a wrapper widget; the status line is a full-width form row below them.
class ThemeSelector final : public QObject {
    Q_OBJECT

public:
    // `themeFilePath` is theme.ini; empty (tests) offers only the built-in
    // themes and disables editing the file. Widgets are children of `page`.
    ThemeSelector(QString themeFilePath, QWidget *page);

    void addToForm(QFormLayout *form, const QString &label);
    void setThemeId(const QString &id);
    [[nodiscard]] QString themeId() const;

private:
    void reload(const QString &selectedId);
    void editThemeFile();

    QString themeFilePath_;
    QComboBox *theme_ = nullptr;
    QPushButton *edit_ = nullptr;
    QPushButton *reload_ = nullptr;
    QLabel *status_ = nullptr;
};
