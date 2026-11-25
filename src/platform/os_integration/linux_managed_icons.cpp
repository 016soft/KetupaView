#include "linux_managed_icons.h"

#include "linux_owned_files.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace ketupaview::platform::linux_detail {

QString contextMenuIconName(const IntegrationOptions &options)
{
    return QStringLiteral("ketupaview-menu-") + ownerIdentity(options);
}

QString hicolorIconPath(const IntegrationOptions &options, const QString &name, int size)
{
    return options.dataHome +
           QStringLiteral("/icons/hicolor/%1x%1/apps/%2.png").arg(size).arg(name);
}

bool prepareManagedIcons(const IntegrationOptions &options, const QString &name,
                         bool entryOwned, QVector<ManagedIconTarget> *targets, QString *error)
{
    // Older versions copied the full-resolution application resource to
    // 512x512. Users may also have manually copied that same PNG to 256x256
    // to work around Plasma's missing taskbar icon. Both are safe to migrate.
    QFile legacyResource(QStringLiteral(":/icons/ketupaview.png"));
    const QByteArray legacyPng = legacyResource.open(QIODevice::ReadOnly)
        ? legacyResource.readAll() : QByteArray();
    targets->clear();
    for (const int size : iconSizes) {
        QFile resource(QStringLiteral(":/integration/icons/%1x%1.png").arg(size));
        if (!resource.open(QIODevice::ReadOnly)) {
            *error = QCoreApplication::translate(
                "OsIntegration", "The KetupaView application icon is unavailable.");
            return false;
        }
        ManagedIconTarget target;
        target.path = hicolorIconPath(options, name, size);
        target.png = resource.readAll();
        if (target.png.isEmpty()) {
            *error = QCoreApplication::translate(
                "OsIntegration", "The KetupaView application icon is unavailable.");
            return false;
        }
        const QFileInfo info(target.path);
        if (info.isSymLink()) {
            *error = QCoreApplication::translate(
                "OsIntegration", "A different icon already uses this integration name.");
            return false;
        }
        target.exists = info.exists();
        if (target.exists) {
            QFile existing(target.path);
            if (!existing.open(QIODevice::ReadOnly)) {
                *error = existing.errorString();
                return false;
            }
            const QByteArray currentPng = existing.readAll();
            target.upToDate = currentPng == target.png;
            const bool knownLegacy = !legacyPng.isEmpty() && currentPng == legacyPng;
            if (!target.upToDate && !knownLegacy && !entryOwned) {
                // Preflight every size before touching any icon or desktop
                // file. Without an owned entry, an unknown icon may be
                // user-made or unrelated, so it is never replaced.
                *error = QCoreApplication::translate(
                    "OsIntegration", "A different icon already uses this integration name.");
                return false;
            }
        }
        targets->append(std::move(target));
    }
    return true;
}

bool applyManagedIcons(const QVector<ManagedIconTarget> &targets, bool install,
                       QString *error, QVector<QString> *createdPaths)
{
    for (const ManagedIconTarget &target : targets) {
        if (!install) {
            if (target.exists && !QFile::remove(target.path)) {
                *error = QCoreApplication::translate(
                    "OsIntegration", "Cannot remove the registered icon.");
                return false;
            }
            continue;
        }
        if (target.upToDate) {
            continue;
        }
        if (!QDir().mkpath(QFileInfo(target.path).absolutePath())) {
            *error = QCoreApplication::translate(
                "OsIntegration", "Cannot create the user icon directory.");
            return false;
        }
        QSaveFile file(target.path);
        if (!file.open(QIODevice::WriteOnly) ||
            file.write(target.png) != target.png.size() || !file.commit()) {
            *error = file.errorString();
            return false;
        }
#ifndef Q_OS_WIN
        if (!QFile::setPermissions(target.path,
                QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                QFileDevice::ReadGroup | QFileDevice::ReadOther)) {
            *error = QCoreApplication::translate(
                "OsIntegration", "Cannot set context-menu icon permissions.");
            if (!target.exists) {
                QFile::remove(target.path);
            }
            return false;
        }
#endif
        if (createdPaths && !target.exists) {
            createdPaths->append(target.path);
        }
    }
    return true;
}

bool ensureContextMenuIcon(const IntegrationOptions &options, bool entryOwned, QString *error)
{
    QVector<ManagedIconTarget> targets;
    if (!prepareManagedIcons(options, contextMenuIconName(options), entryOwned, &targets, error)) {
        return false;
    }
    QVector<QString> createdIcons;
    if (!applyManagedIcons(targets, true, error, &createdIcons)) {
        for (const QString &path : createdIcons) {
            QFile::remove(path);
        }
        return false;
    }
    return true;
}

bool removeContextMenuIcon(const IntegrationOptions &options, bool entryOwned, QString *error)
{
    QVector<ManagedIconTarget> targets;
    return prepareManagedIcons(options, contextMenuIconName(options), entryOwned, &targets, error) &&
           applyManagedIcons(targets, false, error);
}

} // namespace ketupaview::platform::linux_detail
