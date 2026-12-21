#pragma once

#include "integration_catalog.h"
#include "integration_types.h"

#include <QByteArray>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

// Writers for the per-user desktop integration files: Dolphin service menus,
// the Nautilus script, and the AppImage "Open with" desktop entry, plus
// detection of stale AppImage registrations whose launcher no longer exists.
// Exec lines follow the Desktop Entry quoting rules.

namespace ketupaview::platform::linux_detail {

QString featureDesktopName(IntegrationFeature feature);

QStringList groupMimes(IntegrationFeature feature, const IntegrationCatalog &catalog);

QString desktopEscape(QString value);

QString desktopQuote(const QString &value);

QString shellQuote(QString value);

// The Nautilus script to manage: ours if present, else an existing script of
// another KetupaView installation (so a handover replaces it instead of adding
// a second entry), else the system-language name.
QString nautilusScriptPath(const IntegrationOptions &options);

// The installation a context-menu file (Dolphin service menu or Nautilus
// script) launches, read from its command line: the Flatpak or a launcher
// path. Empty `path` and no `flatpak` when the command is not recognised.
struct ContextMenuLauncher final {
    bool flatpak = false;
    QString path;
};
ContextMenuLauncher contextMenuLauncher(const QByteArray &body);

QString serviceMenuBody(IntegrationFeature feature, const IntegrationOptions &options,
                        const IntegrationCatalog &catalog);

// Always starts KetupaView with --context-menu; the enabled groups are only
// recorded for nautilusFeatureEnabled() (IntegrationManager::contextMenuNotice).
QString nautilusScriptBody(const IntegrationOptions &options,
                           const QSet<IntegrationFeature> &enabled);

bool nautilusFeatureEnabled(const QString &path, IntegrationFeature feature);

QString appImageDesktopPath(const IntegrationOptions &options);

QString appImageIconName(const IntegrationOptions &options);

bool refreshUserApplicationCache(const IntegrationOptions &options, QString *error);

QString launcherFromDesktopBody(const QByteArray &body);

QVector<QString> staleAppImageDesktopEntries(const IntegrationOptions &options);

bool removeStaleAppImageDesktopEntries(const IntegrationOptions &options, QString *error);

bool writeAppImageAssociation(const IntegrationOptions &options, const IntegrationCatalog &catalog,
                              bool enabled, QString *error);

} // namespace ketupaview::platform::linux_detail
