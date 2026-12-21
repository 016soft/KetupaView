#include "preferences/preferences_dialog.h"
#include "preferences/preferences_page_navigator.h"
#include "os_integration_page_wait.h"
#include "preferences_dialog_theme_diagnostics.h"
#include "theme/application_theme.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QHash>
#include <QHeaderView>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QStyleHints>
#include <QStyleOptionComboBox>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QListWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QVector>

#include <iostream>

namespace {

bool check(bool condition, const char *message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        return false;
    }
    std::cout << "PASS: " << message << '\n';
    return true;
}

struct AppearanceRestore final {
    QPalette palette;
    Qt::ColorScheme colorScheme;

    ~AppearanceRestore()
    {
        QGuiApplication::styleHints()->setColorScheme(colorScheme);
        QApplication::setPalette(palette);
    }
};

void setTestAppearance(ketupaview::AppearanceMode mode)
{
#if defined(Q_OS_WIN)
    QGuiApplication::styleHints()->setColorScheme(
        mode == ketupaview::AppearanceMode::Light ? Qt::ColorScheme::Light
                                                  : Qt::ColorScheme::Dark);
#else
    Q_UNUSED(mode)
#endif
    QApplication::setPalette(ketupaview::ui::themeColors(mode).applicationPalette());
}

struct ControlMetrics final {
    QString key;
    QString className;
    QString parentClass;
    QRect geometry;
    QSize sizeHint;
    QSize minimumSizeHint;
    QSizePolicy sizePolicy;
    QFont font;
    QString state;
    bool enabled = false;
};

struct LayoutMetrics final {
    QString className;
    QRect geometry;
    QMargins margins;
    int spacing = -1;
    QLayout::SizeConstraint sizeConstraint = QLayout::SetDefaultConstraint;
};

struct PopupMetrics final {
    QString viewClass;
    QString styleClass;
    QString delegateClass;
    QSize size;
    QRect firstItem;
    QRect selectedItem;
    int rowHeight = -1;
    QMargins viewMargins;
    QMargins viewportMargins;
    int currentRow = -1;
    bool keyboardMovedSelection = false;
    bool keyboardAcceptedSelection = false;
};

struct DialogMetrics final {
    QSize size;
    QString styleClass;
    QRect tabsGeometry;
    QRect buttonBoxGeometry;
    QSize buttonBoxSizeHint;
    QSize buttonBoxMinimumSizeHint;
    QVector<QRect> buttonGeometries;
    QStringList tabLabels;
    QVector<QRect> tabRects;
    QVector<QRect> pageGeometries;
    QStringList pageClasses;
    QVector<ControlMetrics> controls;
    QVector<LayoutMetrics> layouts;
    QVector<QRect> comboArrows;
    QVector<QPair<QRect, QRect>> spinButtons;
    QVector<QSize> checkboxIndicators;
    PopupMetrics popup;
};

QString controlState(const QWidget *widget)
{
    if (const auto *checkbox = qobject_cast<const QCheckBox *>(widget)) {
        return QString::number(static_cast<int>(checkbox->checkState()));
    }
    if (const auto *combo = qobject_cast<const QComboBox *>(widget)) {
        return QString::number(combo->currentIndex()) + QLatin1Char(':') +
               combo->currentData().toString() + QLatin1Char(':') + combo->currentText();
    }
    if (const auto *spin = qobject_cast<const QSpinBox *>(widget)) {
        return QString::number(spin->value());
    }
    if (const auto *lineEdit = qobject_cast<const QLineEdit *>(widget)) {
        return lineEdit->text();
    }
    if (const auto *keyEdit = qobject_cast<const QKeySequenceEdit *>(widget)) {
        return keyEdit->keySequence().toString(QKeySequence::PortableText);
    }
    if (const auto *button = qobject_cast<const QPushButton *>(widget)) {
        return button->text();
    }
    if (const auto *table = qobject_cast<const QTableWidget *>(widget)) {
        return QString::number(table->rowCount()) + QLatin1Char('x') +
               QString::number(table->columnCount());
    }
    return {};
}

bool isStandardControl(const QWidget *widget)
{
    return qobject_cast<const QComboBox *>(widget) != nullptr ||
           qobject_cast<const QAbstractSpinBox *>(widget) != nullptr ||
           qobject_cast<const QCheckBox *>(widget) != nullptr ||
           qobject_cast<const QLineEdit *>(widget) != nullptr ||
           qobject_cast<const QPushButton *>(widget) != nullptr ||
           qobject_cast<const QKeySequenceEdit *>(widget) != nullptr ||
           qobject_cast<const QTableWidget *>(widget) != nullptr ||
           qobject_cast<const QDialogButtonBox *>(widget) != nullptr ||
           qobject_cast<const QTabBar *>(widget) != nullptr ||
           qobject_cast<const QTabWidget *>(widget) != nullptr ||
           qobject_cast<const QHeaderView *>(widget) != nullptr ||
           qobject_cast<const QAbstractItemView *>(widget) != nullptr;
}

void appendMetrics(DialogMetrics &metrics, QWidget *scope, const QString &scopeName)
{
    QHash<QString, int> occurrences;
    for (QWidget *widget : scope->findChildren<QWidget *>()) {
        if (!isStandardControl(widget)) {
            continue;
        }
        const QString className = QString::fromLatin1(widget->metaObject()->className());
        const QString identity = className + QLatin1Char(':') + widget->objectName();
        const QString key = scopeName + QLatin1Char('/') + identity + QLatin1Char('#') +
                            QString::number(occurrences[identity]++);
        metrics.controls.push_back({key,
                                    className,
                                    widget->parentWidget()
                                        ? QString::fromLatin1(
                                              widget->parentWidget()->metaObject()->className())
                                        : QString(),
                                    widget->geometry(), widget->sizeHint(),
                                    widget->minimumSizeHint(), widget->sizePolicy(), widget->font(),
                                    controlState(widget), widget->isEnabled()});

        if (const auto *combo = qobject_cast<const QComboBox *>(widget)) {
            QStyleOptionComboBox option;
            option.initFrom(combo);
            option.rect = combo->rect();
            option.currentText = combo->currentText();
            option.editable = combo->isEditable();
            option.frame = combo->hasFrame();
            metrics.comboArrows.push_back(combo->style()->subControlRect(
                QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxArrow, combo));
        } else if (const auto *spin = qobject_cast<const QAbstractSpinBox *>(widget)) {
            QStyleOptionSpinBox option;
            option.initFrom(spin);
            option.rect = spin->rect();
            option.frame = spin->hasFrame();
            if (const auto *spinBox = qobject_cast<const QSpinBox *>(spin)) {
                option.buttonSymbols = spinBox->buttonSymbols();
                option.stepEnabled = QAbstractSpinBox::StepNone;
                if (spinBox->wrapping() || spinBox->value() < spinBox->maximum()) {
                    option.stepEnabled |= QAbstractSpinBox::StepUpEnabled;
                }
                if (spinBox->wrapping() || spinBox->value() > spinBox->minimum()) {
                    option.stepEnabled |= QAbstractSpinBox::StepDownEnabled;
                }
            }
            metrics.spinButtons.push_back(
                {spin->style()->subControlRect(QStyle::CC_SpinBox, &option,
                                                QStyle::SC_SpinBoxUp, spin),
                 spin->style()->subControlRect(QStyle::CC_SpinBox, &option,
                                                QStyle::SC_SpinBoxDown, spin)});
        } else if (const auto *checkbox = qobject_cast<const QCheckBox *>(widget)) {
            QStyleOptionButton option;
            option.initFrom(checkbox);
            metrics.checkboxIndicators.push_back(
                {checkbox->style()->pixelMetric(QStyle::PM_IndicatorWidth, &option, checkbox),
                 checkbox->style()->pixelMetric(QStyle::PM_IndicatorHeight, &option, checkbox)});
        }
    }
    for (QLayout *layout : scope->findChildren<QLayout *>()) {
        metrics.layouts.push_back({QString::fromLatin1(layout->metaObject()->className()),
                                   layout->geometry(), layout->contentsMargins(),
                                   layout->spacing(), layout->sizeConstraint()});
    }
}

DialogMetrics measureDialog(PreferencesDialog &dialog, QApplication &app)
{
    DialogMetrics metrics;
    metrics.size = dialog.size();
    metrics.styleClass = QString::fromLatin1(dialog.style()->metaObject()->className());
    auto *tabs = dialog.findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"));
    if (tabs == nullptr) {
        return metrics;
    }
    metrics.tabsGeometry = tabs->geometry();
    for (int index = 0; index < tabs->count(); ++index) {
        tabs->setCurrentIndex(index);
        app.processEvents();
        metrics.tabLabels.push_back(tabs->pageTitle(index));
        metrics.tabRects.push_back(tabs->pageList()->visualItemRect(tabs->pageList()->item(index)));
        QWidget *page = tabs->page(index);
        metrics.pageGeometries.push_back(page->geometry());
        metrics.pageClasses.push_back(QString::fromLatin1(page->metaObject()->className()));
        appendMetrics(metrics, page, tabs->pageTitle(index));
    }
    if (auto *buttonBox = dialog.findChild<QDialogButtonBox *>()) {
        metrics.buttonBoxGeometry = buttonBox->geometry();
        metrics.buttonBoxSizeHint = buttonBox->sizeHint();
        metrics.buttonBoxMinimumSizeHint = buttonBox->minimumSizeHint();
        for (const QPushButton *button : buttonBox->findChildren<QPushButton *>()) {
            metrics.buttonGeometries.push_back(button->geometry());
        }
        appendMetrics(metrics, buttonBox, QStringLiteral("buttons"));
    }
    tabs->setCurrentIndex(0);
    app.processEvents();
    if (auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("folderPageBoundary"))) {
        combo->setCurrentIndex(1);
        combo->showPopup();
        app.processEvents();
        QAbstractItemView *view = combo->view();
        metrics.popup.viewClass = QString::fromLatin1(view->metaObject()->className());
        metrics.popup.styleClass = QString::fromLatin1(view->style()->metaObject()->className());
        metrics.popup.delegateClass =
            QString::fromLatin1(view->itemDelegate()->metaObject()->className());
        metrics.popup.size = view->size();
        metrics.popup.firstItem = view->visualRect(view->model()->index(0, 0));
        metrics.popup.currentRow = view->currentIndex().row();
        metrics.popup.selectedItem =
            view->visualRect(view->model()->index(metrics.popup.currentRow, 0));
        metrics.popup.rowHeight = view->sizeHintForRow(0);
        metrics.popup.viewMargins = view->contentsMargins();
        metrics.popup.viewportMargins = view->viewport()->contentsMargins();
        combo->hidePopup();
        combo->setCurrentIndex(0);
    }
    for (QComboBox *combo : dialog.findChildren<QComboBox *>()) {
        if (combo->count() != 3) {
            continue;
        }
        const int originalIndex = combo->currentIndex();
        combo->setCurrentIndex(0);
        combo->showPopup();
        app.processEvents();
        QAbstractItemView *view = combo->view();
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QApplication::sendEvent(view, &down);
        app.processEvents();
        metrics.popup.keyboardMovedSelection = view->currentIndex().row() == 1;
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(view, &enter);
        app.processEvents();
        metrics.popup.keyboardAcceptedSelection =
            combo->currentIndex() == 1 && !view->isVisible();
        combo->hidePopup();
        combo->setCurrentIndex(originalIndex);
        break;
    }
    return metrics;
}

bool metricsMatch(const DialogMetrics &left, const DialogMetrics &right)
{
    if (left.size != right.size || left.styleClass != right.styleClass ||
        left.tabsGeometry != right.tabsGeometry ||
        left.buttonBoxGeometry != right.buttonBoxGeometry ||
        left.buttonBoxSizeHint != right.buttonBoxSizeHint ||
        left.buttonBoxMinimumSizeHint != right.buttonBoxMinimumSizeHint ||
        left.buttonGeometries != right.buttonGeometries || left.tabLabels != right.tabLabels ||
        left.tabRects != right.tabRects || left.pageGeometries != right.pageGeometries ||
        left.pageClasses != right.pageClasses ||
        left.controls.size() != right.controls.size() || left.layouts.size() != right.layouts.size() ||
        left.comboArrows != right.comboArrows || left.spinButtons != right.spinButtons ||
        left.checkboxIndicators != right.checkboxIndicators ||
        left.popup.viewClass != right.popup.viewClass ||
        left.popup.styleClass != right.popup.styleClass ||
        left.popup.delegateClass != right.popup.delegateClass ||
        left.popup.size != right.popup.size || left.popup.firstItem != right.popup.firstItem ||
        left.popup.selectedItem != right.popup.selectedItem ||
        left.popup.rowHeight != right.popup.rowHeight ||
        left.popup.viewMargins != right.popup.viewMargins ||
        left.popup.viewportMargins != right.popup.viewportMargins ||
        left.popup.currentRow != right.popup.currentRow ||
        left.popup.keyboardMovedSelection != right.popup.keyboardMovedSelection ||
        left.popup.keyboardAcceptedSelection != right.popup.keyboardAcceptedSelection) {
        return false;
    }
    for (qsizetype index = 0; index < left.controls.size(); ++index) {
        const auto &a = left.controls.at(index);
        const auto &b = right.controls.at(index);
        const bool appearanceSelector = a.key.contains(QStringLiteral("QComboBox:appearanceMode#"));
        if (a.key != b.key || a.className != b.className || a.parentClass != b.parentClass ||
            a.geometry != b.geometry || a.sizeHint != b.sizeHint ||
            a.minimumSizeHint != b.minimumSizeHint || a.sizePolicy != b.sizePolicy ||
            a.font != b.font || (!appearanceSelector && a.state != b.state) ||
            a.enabled != b.enabled) {
            return false;
        }
    }
    for (qsizetype index = 0; index < left.layouts.size(); ++index) {
        const auto &a = left.layouts.at(index);
        const auto &b = right.layouts.at(index);
        if (a.className != b.className || a.geometry != b.geometry || a.margins != b.margins ||
            a.spacing != b.spacing || a.sizeConstraint != b.sizeConstraint) {
            return false;
        }
    }
    return true;
}

bool preferencesUseNativeStyle(const QWidget &root, const QApplication &app)
{
    const QString nativeStyle = QString::fromLatin1(app.style()->metaObject()->className());
    if (!root.styleSheet().isEmpty()) {
        return false;
    }
    for (const QWidget *widget : root.findChildren<QWidget *>()) {
        if (isStandardControl(widget) &&
            (!widget->styleSheet().isEmpty() ||
             QString::fromLatin1(widget->style()->metaObject()->className()) != nativeStyle)) {
            return false;
        }
    }
    return QString::fromLatin1(root.style()->metaObject()->className()) == nativeStyle;
}

bool paletteMatchesTheme(const QPalette &palette, const ketupaview::ui::ThemeColors &colors)
{
    const auto rolesMatch = [&palette, &colors](QPalette::ColorGroup group, QColor textColor) {
        return palette.color(group, QPalette::Window) == colors.surface &&
               palette.color(group, QPalette::WindowText) == textColor &&
               palette.color(group, QPalette::Base) == colors.surface &&
               palette.color(group, QPalette::Text) == textColor &&
               palette.color(group, QPalette::Button) == colors.surface &&
               palette.color(group, QPalette::ButtonText) == textColor &&
               palette.color(group, QPalette::AlternateBase) == colors.alternateSurface &&
               palette.color(group, QPalette::ToolTipBase) == colors.alternateSurface &&
               palette.color(group, QPalette::ToolTipText) == textColor &&
               palette.color(group, QPalette::Mid) == colors.border &&
               palette.color(group, QPalette::Highlight) == colors.selection &&
               palette.color(group, QPalette::HighlightedText) == colors.selectionText &&
               palette.color(group, QPalette::PlaceholderText) == colors.mutedText;
    };
    return rolesMatch(QPalette::Active, colors.text) &&
           rolesMatch(QPalette::Inactive, colors.text) &&
           rolesMatch(QPalette::Disabled, colors.mutedText);
}

bool controlsMatchPalette(const PreferencesDialog &dialog,
                          const ketupaview::ui::ThemeColors &colors)
{
    const auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("folderPageBoundary"));
    const auto *spin = dialog.findChild<QSpinBox *>(QStringLiteral("windowBorderWidth"));
    const auto *lineEdit = dialog.findChild<QLineEdit *>(QStringLiteral("windowBorderColor"));
    const auto *checkbox = dialog.findChild<QCheckBox *>(QStringLiteral("showWindowBorder"));
    const QPushButton *button = nullptr;
    if (const auto *box = dialog.findChild<QDialogButtonBox *>()) {
        for (const QPushButton *candidate : box->findChildren<QPushButton *>()) {
            if (candidate->text() == QStringLiteral("Restore defaults")) {
                button = candidate;
                break;
            }
        }
    }
    return combo != nullptr && spin != nullptr && lineEdit != nullptr && checkbox != nullptr &&
           button != nullptr && paletteMatchesTheme(combo->palette(), colors) &&
           paletteMatchesTheme(spin->palette(), colors) &&
           paletteMatchesTheme(lineEdit->palette(), colors) &&
           paletteMatchesTheme(checkbox->palette(), colors) &&
           paletteMatchesTheme(button->palette(), colors);
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    ketupaview::ui::applyPaletteAwareWindowsStyleFallback(app);
    const AppearanceRestore restore{app.palette(), QGuiApplication::styleHints()->colorScheme()};
    bool ok = true;
    const auto defaults = ketupaview::ViewerPreferences::defaults();
    auto samePreferences = defaults;
    samePreferences.showWindowBorder = true;
    const auto darkColors = ketupaview::ui::themeColors(ketupaview::AppearanceMode::Dark);
    const auto lightColors = ketupaview::ui::themeColors(ketupaview::AppearanceMode::Light);

    setTestAppearance(ketupaview::AppearanceMode::Dark);
    PreferencesDialog darkDialog(samePreferences);
    const bool darkPaletteMatches = paletteMatchesTheme(app.palette(), darkColors) &&
                                    paletteMatchesTheme(darkDialog.palette(), darkColors) &&
                                    controlsMatchPalette(darkDialog, darkColors);
    darkDialog.show();
    app.processEvents();
    ok &= preferences_test::waitForOsIntegrationIdle(darkDialog);
    const DialogMetrics darkMetrics = measureDialog(darkDialog, app);
    preferences_test::printThemeDiagnostics(ketupaview::AppearanceMode::Dark, app, darkDialog);
    darkDialog.hide();

    auto lightPreferences = samePreferences;
    lightPreferences.appearanceMode = ketupaview::AppearanceMode::Light;
    setTestAppearance(ketupaview::AppearanceMode::Light);
    PreferencesDialog lightDialog(lightPreferences);
    const bool lightPaletteMatches = paletteMatchesTheme(app.palette(), lightColors) &&
                                     paletteMatchesTheme(lightDialog.palette(), lightColors) &&
                                     controlsMatchPalette(lightDialog, lightColors);
    const auto *darkAppearance = darkDialog.findChild<QComboBox *>(QStringLiteral("appearanceMode"));
    const auto *lightAppearance = lightDialog.findChild<QComboBox *>(QStringLiteral("appearanceMode"));
    const bool appearanceSelectionMatches =
        darkAppearance != nullptr && lightAppearance != nullptr &&
        darkAppearance->currentData().toInt() == static_cast<int>(ketupaview::AppearanceMode::Dark) &&
        lightAppearance->currentData().toInt() == static_cast<int>(ketupaview::AppearanceMode::Light);
    lightDialog.show();
    app.processEvents();
    ok &= preferences_test::waitForOsIntegrationIdle(lightDialog);
    const DialogMetrics lightMetrics = measureDialog(lightDialog, app);
    preferences_test::printThemeDiagnostics(ketupaview::AppearanceMode::Light, app, lightDialog);
    lightDialog.hide();

    setTestAppearance(ketupaview::AppearanceMode::Dark);
    PreferencesDialog darkRoundTrip(samePreferences);
    darkRoundTrip.show();
    app.processEvents();
    ok &= preferences_test::waitForOsIntegrationIdle(darkRoundTrip);
    const DialogMetrics darkRoundTripMetrics = measureDialog(darkRoundTrip, app);
    darkRoundTrip.hide();

#if defined(Q_OS_WIN)
    const bool colorSchemeMatches =
        QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    const bool colorSchemeMatches = true;
#endif
    const bool paletteContrastIsCoherent =
        lightColors.surface.lightness() > darkColors.surface.lightness() &&
        lightColors.text.lightness() < lightColors.surface.lightness() &&
        darkColors.text.lightness() > darkColors.surface.lightness() &&
        lightColors.selectionText.lightness() > lightColors.selection.lightness() &&
        darkColors.selectionText.lightness() > darkColors.selection.lightness();
#if defined(Q_OS_WIN)
    const bool menuStylesAreExplicit =
        !ketupaview::ui::menuWidgetStyleSheet(ketupaview::AppearanceMode::Dark).isEmpty() &&
        !ketupaview::ui::menuWidgetStyleSheet(ketupaview::AppearanceMode::Light).isEmpty();
#else
    const bool menuStylesAreExplicit = true;
#endif
    ok &= check(darkPaletteMatches && lightPaletteMatches && paletteContrastIsCoherent,
                "application and effective control palettes use readable mode-specific roles");
    ok &= check(menuStylesAreExplicit,
                "Windows menubar dropdowns use explicit mode-specific colors");
    ok &= check(app.styleSheet().isEmpty() && darkDialog.styleSheet().isEmpty() &&
                    lightDialog.styleSheet().isEmpty() &&
                    preferencesUseNativeStyle(darkDialog, app) &&
                    preferencesUseNativeStyle(lightDialog, app),
                "both Preferences modes use one native style without structural QSS");
    ok &= check(colorSchemeMatches && appearanceSelectionMatches &&
                    metricsMatch(darkMetrics, lightMetrics) &&
                    darkMetrics.popup.keyboardMovedSelection &&
                    darkMetrics.popup.keyboardAcceptedSelection &&
                    lightMetrics.popup.keyboardMovedSelection &&
                    lightMetrics.popup.keyboardAcceptedSelection &&
                    metricsMatch(darkMetrics, darkRoundTripMetrics),
                "Dark-Light-Dark preserves widget tree, metrics, popup, and interactions");
#if defined(Q_OS_WIN)
    QApplication::setStyle(QStringLiteral("windowsvista"));
    ketupaview::ui::applyPaletteAwareWindowsStyleFallback(app);
    const bool vistaStyleUsesPaletteAwareFallback =
        QString::fromLatin1(app.style()->metaObject()->className()) ==
        QStringLiteral("QFusionStyle");
    QApplication::setStyle(QStringLiteral("windows"));
    ketupaview::ui::applyPaletteAwareWindowsStyleFallback(app);
    const bool otherWindowsStyleIsPreserved =
        QString::fromLatin1(app.style()->metaObject()->className()) ==
        QStringLiteral("QWindowsStyle");
    ok &= check(vistaStyleUsesPaletteAwareFallback && otherWindowsStyleIsPreserved,
                "only QWindowsVistaStyle opts into the palette-aware fallback");
#endif
    return ok ? 0 : 1;
}
