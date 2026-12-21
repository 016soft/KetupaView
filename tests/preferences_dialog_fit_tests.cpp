// Checks that Preferences fits small screens in every language.
//
// A window manager cannot fit a window whose minimum size is larger than the
// screen's free area; GNOME (Mutter) then places it partly off screen. These
// tests measure the dialog's real minimum size, so they need no desktop.
#include "i18n/application_language_manager.h"
#include "preferences/preferences_dialog.h"
#include "preferences/preferences_page_navigator.h"

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QFormLayout>
#include <QLayout>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>

#include <iostream>

namespace {

bool check(bool condition, const std::string &message)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << message << '\n';
    return condition;
}

std::string text(const QSize &size)
{
    return std::to_string(size.width()) + "x" + std::to_string(size.height());
}

// GNOME's default UI font is 11 pt, larger than KDE's and Windows' 10 and 9 pt.
constexpr double GnomeFontPointSize = 11.0;

// The dialog's minimum size must stay far below any real screen's free area
// (in logical pixels), so a window manager can always fit it; before pages
// scrolled it was up to 1058x985.
const QSize MinimumSizeLimit(640, 400);

// A 1366x768 laptop at 125 % scaling, less GNOME's top bar.
const QSize LaptopFreeArea(1093, 582);
// A 4K screen at 100 %: everything must fit without scrolling.
const QSize LargeFreeArea(3840, 2100);

struct Scrolling {
    QStringList vertical;
    QStringList horizontal;
};

// Shows each page in turn and lists the pages that need a scroll bar. With
// KETUPAVIEW_TEST_SCREENSHOT_DIR set, saves each page as `<name>-<index>.png`.
Scrolling scrollingPages(PreferencesPageNavigator *pages, const QString &name)
{
    Scrolling scrolling;
    const QString screenshots = qEnvironmentVariable("KETUPAVIEW_TEST_SCREENSHOT_DIR");
    for (int index = 0; index < pages->count(); ++index) {
        pages->setCurrentIndex(index);
        for (int pass = 0; pass < 5; ++pass) {
            QApplication::processEvents();
        }
        if (!screenshots.isEmpty()) {
            pages->window()->grab().save(
                QDir(screenshots).filePath(QStringLiteral("%1-%2.png").arg(name).arg(index)));
        }
        const auto *area = qobject_cast<QScrollArea *>(pages->pageStack()->currentWidget());
        if (area == nullptr) {
            continue;
        }
        if (area->verticalScrollBar()->isVisible()) {
            scrolling.vertical << pages->pageTitle(index);
        }
        if (area->horizontalScrollBar()->isVisible()) {
            scrolling.horizontal << pages->pageTitle(index);
        }
    }
    return scrolling;
}

// Rows whose field is below its label instead of beside it.
QStringList wrappedRows(PreferencesPageNavigator *pages)
{
    QStringList wrapped;
    for (int index = 0; index < pages->count(); ++index) {
        for (QFormLayout *form : pages->page(index)->findChildren<QFormLayout *>()) {
            for (int row = 0; row < form->rowCount(); ++row) {
                QLayoutItem *label = form->itemAt(row, QFormLayout::LabelRole);
                QLayoutItem *field = form->itemAt(row, QFormLayout::FieldRole);
                if (label != nullptr && field != nullptr && label->widget() != nullptr &&
                    label->widget()->isVisible() &&
                    field->geometry().top() >= label->geometry().bottom()) {
                    wrapped << pages->pageTitle(index) + QStringLiteral(" / ") +
                                   label->widget()->property("text").toString();
                }
            }
        }
    }
    return wrapped;
}

std::string joined(const QStringList &titles)
{
    return titles.isEmpty() ? std::string("none") : titles.join(QStringLiteral(", ")).toStdString();
}

void printPageMinimums(PreferencesPageNavigator *pages)
{
    for (int index = 0; index < pages->count(); ++index) {
        std::cout << "  page " << pages->pageTitle(index).toStdString() << ": "
                  << text(pages->page(index)->minimumSizeHint()) << '\n';
        for (QWidget *child : pages->page(index)->findChildren<QWidget *>()) {
            if (child->minimumSizeHint().width() > 300) {
                std::cout << "    " << child->metaObject()->className() << " "
                          << child->objectName().toStdString() << " "
                          << text(child->minimumSizeHint()) << " "
                          << child->property("text").toString().left(60).toStdString() << '\n';
            }
        }
    }
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const bool verbose = app.arguments().contains(QStringLiteral("--verbose"));
    const auto defaults = ketupaview::ViewerPreferences::defaults(16 * 1024);
    QFont font = QApplication::font();
    font.setPointSizeF(GnomeFontPointSize);
    QApplication::setFont(font);

    bool ok = true;
    ketupaview::i18n::ApplicationLanguageManager languages(&app);
    for (const QString &language : {QStringLiteral("en"), QStringLiteral("de"),
                                    QStringLiteral("hu"), QStringLiteral("it"),
                                    QStringLiteral("ja")}) {
        static_cast<void>(languages.activate(language));
        PreferencesDialog dialog(defaults);
        dialog.layout()->activate();
        const QSize minimum = dialog.minimumSizeHint().expandedTo(dialog.minimumSize());
        const std::string label = language.toStdString() + " " +
                                  dialog.style()->name().toStdString() + " " +
                                  std::to_string(GnomeFontPointSize) + " pt";
        ok &= check(minimum.width() <= MinimumSizeLimit.width() &&
                        minimum.height() <= MinimumSizeLimit.height(),
                    "Preferences minimum " + text(minimum) + " fits " +
                        text(MinimumSizeLimit) + " (" + label + ")");
        auto *pages =
            dialog.findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"));
        if (pages == nullptr) {
            ok &= check(false, "Preferences has a page navigator (" + label + ")");
            continue;
        }

        // Opened on a large screen, every page shows without scrolling.
        // Windows keeps a window within the real screen, which on a test
        // machine can be smaller than the size asked for.
        dialog.fitToAvailableArea(LargeFreeArea);
        const QSize requested = dialog.size();
        dialog.show();
        const Scrolling large = scrollingPages(pages, language + QStringLiteral("-large"));
        if (dialog.size() != requested) {
            std::cout << "SKIP: the screen keeps Preferences at " << text(dialog.size())
                      << " instead of " << text(requested) << " (" << label << ")\n";
        } else {
            ok &= check(large.vertical.isEmpty() && large.horizontal.isEmpty(),
                        "on a large screen no page scrolls (" + label + "; size " +
                            text(dialog.size()) + "; vertical: " + joined(large.vertical) +
                            "; horizontal: " + joined(large.horizontal) + ")");
        }
        ok &= check(wrappedRows(pages).isEmpty(),
                    "on a large screen every field stays beside its label (" + label +
                        "; wrapped: " + joined(wrappedRows(pages)) + ")");

        // On a small laptop the dialog stays within the screen and tall pages
        // scroll vertically only; no text is pushed sideways out of view.
        dialog.fitToAvailableArea(LaptopFreeArea);
        const Scrolling laptop = scrollingPages(pages, language + QStringLiteral("-laptop"));
        ok &= check(dialog.width() <= LaptopFreeArea.width() &&
                        dialog.height() <= LaptopFreeArea.height(),
                    "on a laptop screen Preferences opens at " + text(dialog.size()) +
                        ", within " + text(LaptopFreeArea) + " (" + label + ")");
        ok &= check(laptop.horizontal.isEmpty(),
                    "on a laptop screen no page scrolls sideways (" + label +
                        "; vertical: " + joined(laptop.vertical) +
                        "; horizontal: " + joined(laptop.horizontal) + ")");
        dialog.hide();
        if (verbose) {
            printPageMinimums(pages);
        }
    }

    // Opened normally, the dialog fits the screen it is on (the offscreen
    // platform's screen is only 800x800).
    {
        static_cast<void>(languages.activate(QStringLiteral("de")));
        PreferencesDialog dialog(defaults);
        dialog.show();
        QApplication::processEvents();
        const QRect available = dialog.screen()->availableGeometry();
        ok &= check(dialog.width() <= available.width() && dialog.height() <= available.height(),
                    "Preferences opens at " + text(dialog.size()) + " on a " +
                        text(available.size()) + " screen");
    }
    return ok ? 0 : 1;
}
