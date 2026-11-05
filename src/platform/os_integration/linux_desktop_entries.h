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

QString nautilusScriptPath(const IntegrationOptions &options);

QString serviceMenuBody(IntegrationFeature feature, const IntegrationOptions &options,
                        const IntegrationCatalog &catalog);

QString nautilusScriptBody(const IntegrationOptions &options, const IntegrationCatalog &catalog,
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
