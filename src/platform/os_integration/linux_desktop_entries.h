#pragma once

#include "integration_catalog.h"
#include "integration_types.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

// Shared Desktop Entry / key-file helpers for the per-user integration files,
// the launcher read back from a context-menu file, and the AppImage
// "Open with" desktop entry with detection of stale AppImage registrations
// whose launcher no longer exists. The context-menu files themselves are
// written by linux_file_manager_actions (Dolphin, Nemo) and
// linux_context_scripts (Nautilus, Caja).

namespace ketupaview::platform::linux_detail {

// `key=English` followed by `key[language]=translation` for each translated
// language; the desktop environment picks the one for its locale.
QString localizedDesktopKey(const QString &key, const char *sourceText);

// The string-value escapes of a key file (Desktop Entry, Nemo action):
// backslash, newline, tab and carriage return.
QString keyFileEscape(QString value);

// Undoes keyFileEscape() (and \s); other backslash sequences are kept.
QString keyFileUnescape(QStringView value);

// An Exec argument for a double-quoted Desktop Entry argument, including the
// key-file escaping, so GLib and KDE read back the original text.
QString desktopEscape(QString value);

QString desktopQuote(const QString &value);

// A POSIX shell single-quoted word; also what GLib's g_shell_parse_argv reads.
QString shellQuote(QString value);

// The installation a context-menu file (Dolphin service menu, Nemo action,
// Nautilus or Caja script) launches, read from its command line: the Flatpak
// or a launcher path. Empty `path` and no `flatpak` when the command is not
// recognised.
struct ContextMenuLauncher final {
    bool flatpak = false;
    QString path;
};
ContextMenuLauncher contextMenuLauncher(const QByteArray &body);

QString appImageDesktopPath(const IntegrationOptions &options);

QString appImageIconName(const IntegrationOptions &options);

bool refreshUserApplicationCache(const IntegrationOptions &options, QString *error);

QString launcherFromDesktopBody(const QByteArray &body);

QVector<QString> staleAppImageDesktopEntries(const IntegrationOptions &options);

bool removeStaleAppImageDesktopEntries(const IntegrationOptions &options, QString *error);

bool writeAppImageAssociation(const IntegrationOptions &options, const IntegrationCatalog &catalog,
                              bool enabled, QString *error);

} // namespace ketupaview::platform::linux_detail
