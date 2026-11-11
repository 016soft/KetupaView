#include "theme_selector.h"

#include "wrapped_note.h"

#include "theme/theme_file.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QWidget>

using namespace ketupaview::ui::themes;

namespace {

// Problems are listed in the status line; a long list is cut short.
constexpr int MaximumListedWarnings = 5;

} // namespace

ThemeSelector::ThemeSelector(QString themeFilePath, QWidget *page)
    : QObject(page)
    , themeFilePath_(std::move(themeFilePath))
{
    theme_ = new QComboBox(page);
    theme_->setObjectName(QStringLiteral("theme"));
    theme_->setToolTip(tr("Look of the media controls, notifications, EXIF information and "
                          "page counter. Every theme has the same controls."));
    edit_ = new QPushButton(tr("Edit theme file"), page);
    edit_->setObjectName(QStringLiteral("editThemeFile"));
    edit_->setToolTip(tr("Opens theme.ini, where themes can change position, colors, sizes and "
                         "borders. It is created with instructions if it does not exist."));
    edit_->setEnabled(!themeFilePath_.isEmpty());
    reload_ = new QPushButton(tr("Reload"), page);
    reload_->setObjectName(QStringLiteral("reloadThemes"));
    status_ = new QLabel(page);
    status_->setObjectName(QStringLiteral("themeStatus"));
    makeWrappedNote(status_);
    status_->setMinimumWidth(0);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    connect(edit_, &QPushButton::clicked, this, &ThemeSelector::editThemeFile);
    connect(reload_, &QPushButton::clicked, this, [this] { reload(themeId()); });
    reload(QString::fromLatin1(DefaultThemeId));
}

void ThemeSelector::addToForm(QFormLayout *form, const QString &label)
{
    auto *row = new QHBoxLayout;
    row->addWidget(theme_, 1);
    row->addWidget(edit_);
    row->addWidget(reload_);
    form->addRow(label, row);
    // A full-width row from the label column, so a long theme.ini path
    // needs few lines.
    form->addRow(status_);
}

void ThemeSelector::setThemeId(const QString &id)
{
    reload(id);
}

QString ThemeSelector::themeId() const
{
    return theme_->currentData().toString();
}

void ThemeSelector::reload(const QString &selectedId)
{
    const ThemeCatalog catalog = loadThemes(themeFilePath_);
    theme_->clear();
    for (const ViewerTheme &theme : catalog.themes) {
        theme_->addItem(theme.name, theme.id);
    }
    if (!selectedId.isEmpty() && !catalog.contains(selectedId)) {
        // Kept selectable so saving Preferences does not silently switch away
        // from a theme whose section was removed or renamed in the file.
        theme_->addItem(tr("%1 (not found, uses the default)").arg(selectedId), selectedId);
    }
    const int index = theme_->findData(selectedId);
    theme_->setCurrentIndex(index >= 0 ? index : 0);

    QString status;
    if (themeFilePath_.isEmpty()) {
        status = tr("Only the built-in themes are available.");
    } else if (!catalog.fileExists) {
        status = tr("Custom themes can be added in %1.")
                     .arg(QDir::toNativeSeparators(themeFilePath_));
    } else if (catalog.warnings.isEmpty()) {
        status = tr("Theme file: %1").arg(QDir::toNativeSeparators(themeFilePath_));
    } else {
        QStringList shown = catalog.warnings.mid(0, MaximumListedWarnings);
        if (catalog.warnings.size() > MaximumListedWarnings) {
            shown.append(tr("…and %n more.", nullptr,
                            static_cast<int>(catalog.warnings.size() - MaximumListedWarnings)));
        }
        status = tr("Problems in %1 (those settings are ignored):\n%2")
                     .arg(QDir::toNativeSeparators(themeFilePath_), shown.join(QLatin1Char('\n')));
    }
    status_->setText(status);
}

void ThemeSelector::editThemeFile()
{
    if (!ensureThemeFile(themeFilePath_)) {
        status_->setText(
            tr("%1 could not be created.").arg(QDir::toNativeSeparators(themeFilePath_)));
        return;
    }
    (void)QDesktopServices::openUrl(QUrl::fromLocalFile(themeFilePath_));
    reload(themeId());
}
