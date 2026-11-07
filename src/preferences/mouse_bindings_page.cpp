#include "mouse_bindings_page.h"

#include "wrapped_note.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

using ketupaview::MouseAction;
using ketupaview::MouseInput;

QList<MouseInput> MouseBindingsPage::inputs()
{
    return {MouseInput::LeftButton, MouseInput::MiddleButton, MouseInput::RightButton,
            MouseInput::BackButton, MouseInput::ForwardButton, MouseInput::WheelUp,
            MouseInput::WheelDown, MouseInput::DoubleClick, MouseInput::LeftSideClick,
            MouseInput::RightSideClick};
}

MouseBindingsPage::MouseBindingsPage(const ketupaview::ViewerPreferences &preferences,
                                     QWidget *parent)
    : QWidget(parent)
{
    auto *mouseLayout = new QVBoxLayout(this);
    auto *mouseNote = new QLabel(
        QCoreApplication::translate(
            "PreferencesDialog",
            "Back/Forward use Qt's standard BackButton/ForwardButton events. Physical X/Y labels can vary by device."),
        this);
    makeWrappedNote(mouseNote);
    mouseLayout->addWidget(mouseNote);
    table_ = new QTableWidget(this);
    table_->setColumnCount(2);
    table_->setHorizontalHeaderLabels(
        {QCoreApplication::translate("PreferencesDialog", "Mouse input"),
         QCoreApplication::translate("PreferencesDialog", "Action")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->verticalHeader()->hide();
    setPreferences(preferences);
    mouseLayout->addWidget(table_);
}

void MouseBindingsPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    const QList<MouseAction> actions{
        MouseAction::None, MouseAction::Pan, MouseAction::OpenImage, MouseAction::OpenFolder,
        MouseAction::PreviousPage, MouseAction::NextPage, MouseAction::PreviousCollection,
        MouseAction::NextCollection, MouseAction::ZoomIn, MouseAction::ZoomOut,
        MouseAction::FitToWindow, MouseAction::FitToWidth, MouseAction::ActualSize,
        MouseAction::ToggleFullscreen, MouseAction::RotateClockwise,
        MouseAction::RotateCounterClockwise, MouseAction::FlipHorizontal, MouseAction::FlipVertical,
    };
    const QList<MouseInput> rows = inputs();
    editors_.clear();
    table_->setRowCount(rows.size());
    for (int row = 0; row < rows.size(); ++row) {
        const MouseInput input = rows.at(row);
        table_->setItem(row, 0, new QTableWidgetItem(ketupaview::mouseInputName(input)));
        auto *combo = new QComboBox(table_);
        combo->setObjectName(QStringLiteral("mouseAction_%1").arg(static_cast<int>(input)));
        for (const MouseAction action : actions) {
            combo->addItem(ketupaview::mouseActionName(action), static_cast<int>(action));
        }
        const int selected =
            combo->findData(static_cast<int>(ketupaview::mouseAction(preferences, input)));
        combo->setCurrentIndex(selected < 0 ? 0 : selected);
        editors_.push_back(combo);
        table_->setCellWidget(row, 1, combo);
    }
}

void MouseBindingsPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    const QList<MouseInput> rows = inputs();
    for (std::size_t row = 0; row < editors_.size(); ++row) {
        preferences.mouseActions[static_cast<int>(rows.at(static_cast<qsizetype>(row)))] =
            static_cast<MouseAction>(editors_[row]->currentData().toInt());
    }
}
