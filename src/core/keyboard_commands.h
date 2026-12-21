#pragma once

#include <QString>
#include <QStringList>

namespace ketupaview {

// The keyboard-bindable commands. Each command ID is at the same time the
// QAction objectName, the [keyboard] settings key and the Preferences row
// identity, so IDs are persisted and must never change. The table itself
// lives in keyboard_commands.cpp so lupdate extracts the display names.

// Command IDs in Preferences row order.
[[nodiscard]] const QStringList &keyboardCommandIds();

// Portable-text default shortcut ("" when unbound); empty for unknown IDs.
[[nodiscard]] QString defaultKeyboardShortcut(const QString &commandId);

// Translated display name; unknown IDs are returned unchanged.
[[nodiscard]] QString commandName(const QString &commandId);

} // namespace ketupaview
