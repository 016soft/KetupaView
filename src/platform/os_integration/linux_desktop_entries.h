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

class KeyFileWriter;

// `key=English` followed by `key[language]=translation` for each language
// the OsIntegration catalogs translate `sourceText` into; the desktop
// environment picks the one for its locale.
void setTranslated(KeyFileWriter &file, QStringView key, const char *sourceText);

// Undoes the key-file string escapes (KeyFileWriter::escapeValue); other
// backslash sequences are kept.
QString keyFileUnescape(QStringView value);

// `value` as one double-quoted argument of a Desktop Entry Exec line
// (\\ \" \` \$ escaped, % doubled). Write it with KeyFileWriter, which adds
// the key-file escapes, so GLib and KDE read back the original text.
QString desktopExecQuote(QString value);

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

// The AppImage "Open with" desktop entry, without the ownership header.
QString appImageDesktopBody(const IntegrationOptions &options, const IntegrationCatalog &catalog);

bool writeAppImageAssociation(const IntegrationOptions &options, const IntegrationCatalog &catalog,
                              bool enabled, QString *error);

} // namespace ketupaview::platform::linux_detail
