#include "preferences_dialog_theme_diagnostics.h"

#include "preferences/preferences_dialog.h"
#include "preferences/preferences_page_navigator.h"
#include "theme/application_theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QPixmap>
#include <QSpinBox>
#include <QStyle>
#include <QStyleHints>
#include <QSysInfo>
#include <QListWidget>
#include <QTabWidget>

#include <algorithm>
#include <iostream>
#include <utility>

namespace preferences_test {
namespace {

const char *modeName(ketupaview::AppearanceMode mode)
{
    return mode == ketupaview::AppearanceMode::Light ? "light" : "dark";
}

QString colorSchemeName(Qt::ColorScheme scheme)
{
    switch (scheme) {
    case Qt::ColorScheme::Light: return QStringLiteral("Light");
    case Qt::ColorScheme::Dark: return QStringLiteral("Dark");
    case Qt::ColorScheme::Unknown: return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unrecognized(%1)").arg(static_cast<int>(scheme));
}

void printPaletteDiagnostics(const char *mode, const char *name, const QPalette &palette)
{
    const auto colorName = [&palette](QPalette::ColorGroup group, QPalette::ColorRole role) {
        return palette.color(group, role).name(QColor::HexArgb).toStdString();
    };
    for (const auto &[group, groupName] :
         {std::pair{QPalette::Active, "active"}, std::pair{QPalette::Inactive, "inactive"},
          std::pair{QPalette::Disabled, "disabled"}}) {
        std::cout << "THEME_DIAGNOSTIC mode=" << mode << " palette=" << name
                  << " group=" << groupName
                  << " Window=" << colorName(group, QPalette::Window)
                  << " WindowText=" << colorName(group, QPalette::WindowText)
                  << " Base=" << colorName(group, QPalette::Base)
                  << " Text=" << colorName(group, QPalette::Text)
                  << " Button=" << colorName(group, QPalette::Button)
                  << " ButtonText=" << colorName(group, QPalette::ButtonText)
                  << " Highlight=" << colorName(group, QPalette::Highlight)
                  << " HighlightedText=" << colorName(group, QPalette::HighlightedText) << '\n';
    }
}

void printWidgetDiagnostics(const char *mode, const char *name, const QWidget *widget)
{
    if (widget == nullptr) {
        std::cout << "THEME_DIAGNOSTIC mode=" << mode << " widget=" << name << " missing\n";
        return;
    }
    const QRect geometry = widget->geometry();
    std::cout << "THEME_DIAGNOSTIC mode=" << mode << " widget=" << name
              << " class=" << widget->metaObject()->className()
              << " style=" << widget->style()->metaObject()->className()
              << " parent="
              << (widget->parentWidget() ? widget->parentWidget()->metaObject()->className()
                                         : "<none>")
              << " geometry=" << geometry.x() << ',' << geometry.y() << ',' << geometry.width()
              << ',' << geometry.height() << " visible=" << widget->isVisible()
              << " enabled=" << widget->isEnabled()
              << " activeWindow=" << widget->isActiveWindow()
              << " autoFillBackground=" << widget->autoFillBackground()
              << " styledBackground=" << widget->testAttribute(Qt::WA_StyledBackground)
              << " explicitPalette=" << widget->testAttribute(Qt::WA_SetPalette)
              << " backgroundRole=" << static_cast<int>(widget->backgroundRole())
              << " foregroundRole=" << static_cast<int>(widget->foregroundRole())
              << " hasStyleSheet=" << !widget->styleSheet().isEmpty() << '\n';
    printPaletteDiagnostics(mode, name, widget->palette());
}

void saveAppearanceScreenshots(ketupaview::AppearanceMode mode, QApplication &app,
                               PreferencesDialog &dialog, QMenu *menu)
{
    const QString directory = qEnvironmentVariable("KETUPAVIEW_THEME_DIAGNOSTICS_DIR");
    if (directory.isEmpty()) {
        return;
    }
    if (!QDir().mkpath(directory)) {
        std::cout << "THEME_DIAGNOSTIC unable toCreateScreenshotDirectory="
                  << directory.toStdString() << '\n';
        return;
    }

    const QString modeText = QString::fromLatin1(modeName(mode));
    const auto save = [&directory, &modeText](QWidget &widget, const QString &name) {
        const QString path = QDir(directory).filePath(
            QStringLiteral("preferences-%1-%2.png").arg(modeText, name));
        const bool saved = widget.grab().save(path);
        std::cout << "THEME_DIAGNOSTIC screenshot=" << path.toStdString()
                  << " saved=" << saved << '\n';
    };

    if (menu != nullptr && menu->isVisible()) {
        const QString path = QDir(directory).filePath(
            QStringLiteral("menubar-menu-%1.png").arg(modeText));
        const bool saved = menu->grab().save(path);
        std::cout << "THEME_DIAGNOSTIC screenshot=" << path.toStdString()
                  << " saved=" << saved << '\n';
    }

    if (auto *tabs = dialog.findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"))) {
        const int originalIndex = tabs->currentIndex();
        const int pagesToCapture = std::min(tabs->count(), 2);
        for (int index = 0; index < pagesToCapture; ++index) {
            tabs->setCurrentIndex(index);
            app.processEvents();
            save(dialog, index == 0 ? QStringLiteral("general") : QStringLiteral("view"));
        }
        tabs->setCurrentIndex(originalIndex);
        app.processEvents();
    }
}

} // namespace

void printThemeDiagnostics(ketupaview::AppearanceMode mode, QApplication &app,
                           PreferencesDialog &dialog)
{
    const char *modeText = modeName(mode);
    std::cout << "THEME_DIAGNOSTIC mode=" << modeText << " qt=" << qVersion()
              << " osKernel=" << QSysInfo::kernelVersion().toStdString()
              << " appStyle=" << app.style()->metaObject()->className()
              << " colorScheme="
              << colorSchemeName(QGuiApplication::styleHints()->colorScheme()).toStdString()
              << " appStyleSheet=" << !app.styleSheet().isEmpty()
              << " dialogActive=" << dialog.isActiveWindow() << '\n';
    printPaletteDiagnostics(modeText, "application", app.palette());
    printWidgetDiagnostics(modeText, "dialog", &dialog);

    auto *tabs = dialog.findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"));
    printWidgetDiagnostics(modeText, "tabs", tabs);
    printWidgetDiagnostics(modeText, "pageList", tabs != nullptr ? tabs->pageList() : nullptr);
    printWidgetDiagnostics(modeText, "firstPage",
                           tabs != nullptr && tabs->count() > 0 ? tabs->page(0) : nullptr);
    QLabel *visibleLabel = nullptr;
    for (QLabel *label : dialog.findChildren<QLabel *>()) {
        if (label->isVisible()) {
            visibleLabel = label;
            break;
        }
    }
    printWidgetDiagnostics(modeText, "visibleLabel", visibleLabel);
    printWidgetDiagnostics(modeText, "appearanceCombo",
                           dialog.findChild<QComboBox *>(QStringLiteral("appearanceMode")));
    printWidgetDiagnostics(modeText, "folderBoundaryCombo",
                           dialog.findChild<QComboBox *>(QStringLiteral("folderPageBoundary")));
    printWidgetDiagnostics(modeText, "folderBoundaryCheckbox",
                           dialog.findChild<QCheckBox *>(
                               QStringLiteral("rememberCollectionPosition")));
    printWidgetDiagnostics(modeText, "borderWidthSpin",
                           dialog.findChild<QSpinBox *>(QStringLiteral("windowBorderWidth")));

    QMenu menu;
    menu.addAction(QStringLiteral("Open file..."));
    menu.addAction(QStringLiteral("Open folder..."));
    menu.addSeparator();
    menu.addAction(QStringLiteral("Preferences..."));
    menu.addSeparator();
    menu.addAction(QStringLiteral("Exit"));
    menu.setStyleSheet(ketupaview::ui::menuWidgetStyleSheet(mode));
    if (auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("folderPageBoundary"))) {
        combo->showPopup();
        app.processEvents();
        QAbstractItemView *view = combo->view();
        printWidgetDiagnostics(modeText, "comboPopupContainer", view->parentWidget());
        printWidgetDiagnostics(modeText, "comboPopup", view);
        printWidgetDiagnostics(modeText, "comboPopupViewport", view->viewport());
        const QRect firstItem = view->visualRect(view->model()->index(0, 0));
        std::cout << "THEME_DIAGNOSTIC mode=" << modeText << " popupMetrics viewClass="
                  << view->metaObject()->className() << " delegateClass="
                  << view->itemDelegate()->metaObject()->className() << " size="
                  << view->size().width() << ',' << view->size().height() << " viewport="
                  << view->viewport()->size().width() << ',' << view->viewport()->size().height()
                  << " rowHeight=" << view->sizeHintForRow(0) << " firstItem="
                  << firstItem.x() << ',' << firstItem.y() << ',' << firstItem.width() << ','
                  << firstItem.height() << '\n';
        combo->hidePopup();
        app.processEvents();
    }

    menu.popup(dialog.mapToGlobal(QPoint(8, 30)));
    app.processEvents();
    printWidgetDiagnostics(modeText, "menubarMenu", &menu);
    std::cout << "THEME_DIAGNOSTIC mode=" << modeText << " menuStyleSheet="
              << (!menu.styleSheet().isEmpty() ? menu.styleSheet().toStdString() : "<empty>")
              << '\n';
    if (!menu.actions().isEmpty()) {
        const QRect firstAction = menu.actionGeometry(menu.actions().front());
        std::cout << "THEME_DIAGNOSTIC mode=" << modeText << " menuPopupMetrics size="
                  << menu.size().width() << ',' << menu.size().height() << " firstAction="
                  << firstAction.x() << ',' << firstAction.y() << ',' << firstAction.width() << ','
                  << firstAction.height() << '\n';
    }
    saveAppearanceScreenshots(mode, app, dialog, &menu);
    menu.hide();
    app.processEvents();
}

} // namespace preferences_test
