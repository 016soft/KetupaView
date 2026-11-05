#include "keyboard_bindings_page.h"

#include <ketupaview/core/keyboard_commands.h>

#include <QCoreApplication>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

KeyboardBindingsPage::KeyboardBindingsPage(const ketupaview::ViewerPreferences &preferences,
                                           QWidget *parent)
    : QWidget(parent)
{
    auto *keyboardLayout = new QVBoxLayout(this);
    table_ = new QTableWidget(this);
    table_->setColumnCount(2);
    table_->setHorizontalHeaderLabels(
        {QCoreApplication::translate("PreferencesDialog", "Action"),
         QCoreApplication::translate("PreferencesDialog", "Shortcut")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->verticalHeader()->hide();
    populate(preferences);
    keyboardLayout->addWidget(table_);
    conflict_ = new QLabel(this);
    conflict_->setStyleSheet(QStringLiteral("color: #b00020"));
    keyboardLayout->addWidget(conflict_);
}

void KeyboardBindingsPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    populate(preferences);
    conflict_->clear();
}

void KeyboardBindingsPage::populate(const ketupaview::ViewerPreferences &preferences)
{
    const QStringList &actionIds = ketupaview::keyboardCommandIds();
    commandIds_.clear();
    editors_.clear();
    table_->setRowCount(actionIds.size());
    for (int row = 0; row < actionIds.size(); ++row) {
        const QString id = actionIds.at(row);
        commandIds_.push_back(id);
        table_->setItem(row, 0, new QTableWidgetItem(ketupaview::commandName(id)));
        auto *editor = new QKeySequenceEdit(
            QKeySequence(preferences.keyboardShortcuts.value(id), QKeySequence::PortableText),
            table_);
        editor->setObjectName(id + QStringLiteral("ShortcutEditor"));
        editors_.push_back(editor);
        table_->setCellWidget(row, 1, editor);
    }
}

bool KeyboardBindingsPage::validate()
{
    QSet<QString> assigned;
    for (const QKeySequenceEdit *editor : editors_) {
        const QString sequence = editor->keySequence().toString(QKeySequence::PortableText);
        if (sequence.isEmpty()) {
            continue;
        }
        if (assigned.contains(sequence)) {
            conflict_->setText(QCoreApplication::translate(
                                   "PreferencesDialog",
                                   "Shortcut conflict: %1 is assigned more than once.")
                                   .arg(sequence));
            return false;
        }
        assigned.insert(sequence);
    }
    conflict_->clear();
    return true;
}

void KeyboardBindingsPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    for (std::size_t row = 0; row < commandIds_.size(); ++row) {
        preferences.keyboardShortcuts[commandIds_[row]] =
            editors_[row]->keySequence().toString(QKeySequence::PortableText);
    }
}
