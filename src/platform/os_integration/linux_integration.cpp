#include "linux_integration.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QMap>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <utility>

namespace ketupaview::platform {
namespace {

constexpr char ownershipPrefix[] = "# KetupaView-OS-Integration v1 sha256=";
constexpr auto ownershipComment = "# KetupaView OS integration: generated; do not edit";

struct Catalog final {
    QStringList associationMimes;
    QStringList fileHandlerExtensions;
    QStringList imageExtensions;
    QStringList imageMimes;
    QStringList archiveExtensions;
    QStringList archiveMimes;
};

QStringList strings(const QJsonArray &array)
{
    QStringList result;
    for (const QJsonValue &value : array) {
        if (value.isString()) {
            result.append(value.toString());
        }
    }
    return result;
}

Catalog readCatalog()
{
    QFile file(QStringLiteral(":/integration/file-types.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const QJsonObject groups = root.value(QStringLiteral("contextGroups")).toObject();
    const QJsonObject imageGroup = groups.value(QStringLiteral("imagesAndCbz")).toObject();
    const QJsonObject archiveGroup = groups.value(QStringLiteral("zipAnd7z")).toObject();
    return {strings(root.value(QStringLiteral("fileHandlerMimeTypes")).toArray()),
            strings(root.value(QStringLiteral("fileHandlerExtensions")).toArray()),
            strings(imageGroup.value(QStringLiteral("extensions")).toArray()),
            strings(imageGroup.value(QStringLiteral("mimeTypes")).toArray()),
            strings(archiveGroup.value(QStringLiteral("extensions")).toArray()),
            strings(archiveGroup.value(QStringLiteral("mimeTypes")).toArray())};
}

QString featureDesktopName(IntegrationFeature feature)
{
    switch (feature) {
    case IntegrationFeature::ImageAndCbzContextMenu: return QStringLiteral("ketupaview-images-cbz.desktop");
    case IntegrationFeature::ZipAnd7zContextMenu: return QStringLiteral("ketupaview-zip-7z.desktop");
    case IntegrationFeature::FolderContextMenu: return QStringLiteral("ketupaview-folders.desktop");
    case IntegrationFeature::ImageAndCbzAssociation: break;
    }
    return {};
}

QStringList groupMimes(IntegrationFeature feature, const Catalog &catalog)
{
    if (feature == IntegrationFeature::ImageAndCbzContextMenu) {
        return catalog.imageMimes;
    }
    if (feature == IntegrationFeature::ZipAnd7zContextMenu) {
        return catalog.archiveMimes;
    }
    return {QStringLiteral("inode/directory")};
}

QString launcherPath(const IntegrationOptions &options)
{
    const QFileInfo info(options.executablePath);
    if (!info.exists() || !info.isExecutable()) {
        return {};
    }
    return info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
}

QString desktopEscape(QString value)
{
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    value.replace(QLatin1Char('`'), QStringLiteral("\\`"));
    value.replace(QLatin1Char('$'), QStringLiteral("\\$"));
    value.replace(QLatin1Char('%'), QStringLiteral("%%"));
    return value;
}

QString desktopQuote(const QString &value)
{
    return QStringLiteral("\"") + desktopEscape(value) + QStringLiteral("\"");
}

QString shellQuote(QString value)
{
    value.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("'") + value + QStringLiteral("'");
}

QString ownerIdentity(const IntegrationOptions &options)
{
    return QString::fromLatin1(QCryptographicHash::hash(launcherPath(options).toUtf8(),
                                                         QCryptographicHash::Sha256).toHex().left(16));
}

QString ownerFromHeader(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray header = file.readLine();
    if (!header.startsWith(ownershipPrefix)) {
        return {};
    }
    const QByteArray identity = header.mid(sizeof(ownershipPrefix) - 1).trimmed();
    const qsizetype separator = identity.indexOf(" owner=");
    return separator < 0 ? QString()
                          : QString::fromLatin1(identity.mid(separator + 7));
}

QString nautilusScriptPath(const IntegrationOptions &options)
{
    const QString scriptsDirectory = options.dataHome + QStringLiteral("/nautilus/scripts");
    const QString currentOwner = ownerIdentity(options);
    const QDir directory(scriptsDirectory);
    for (const QString &name : directory.entryList(QDir::Files | QDir::NoDotAndDotDot)) {
        const QString candidate = directory.filePath(name);
        if (ownerFromHeader(candidate) == currentOwner) {
            return candidate;
        }
    }
    const QString displayName = QCoreApplication::translate("OsIntegration", "View with KetupaView");
    return scriptsDirectory + QLatin1Char('/') + displayName;
}

QString contextMenuIconName(const IntegrationOptions &options)
{
    return QStringLiteral("ketupaview-menu-") + ownerIdentity(options);
}

// The same pre-rendered Linux icons are already shipped with native packages.
// Reuse their exact PNG bytes in AppImage Open With and Dolphin integrations.
constexpr std::array<int, 11> iconSizes = {
    16, 22, 24, 32, 48, 64, 96, 128, 256, 512, 1024
};

struct ManagedIconTarget {
    QString path;
    QByteArray png;
    bool exists = false;
    bool upToDate = false;
};

QString hicolorIconPath(const IntegrationOptions &options, const QString &name, int size)
{
    return options.dataHome +
           QStringLiteral("/icons/hicolor/%1x%1/apps/%2.png").arg(size).arg(name);
}

bool prepareManagedIcons(const IntegrationOptions &options, const QString &name,
                         QVector<ManagedIconTarget> *targets, QString *error)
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
            if (!target.upToDate && (legacyPng.isEmpty() || currentPng != legacyPng)) {
                // Preflight every size before touching any icon or desktop
                // file. Never replace a user-modified or unrelated icon.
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
                       QString *error, QVector<QString> *createdPaths = nullptr)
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

bool ensureContextMenuIcon(const IntegrationOptions &options, QString *error)
{
    QVector<ManagedIconTarget> targets;
    if (!prepareManagedIcons(options, contextMenuIconName(options), &targets, error)) {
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

bool removeContextMenuIcon(const IntegrationOptions &options, QString *error)
{
    QVector<ManagedIconTarget> targets;
    return prepareManagedIcons(options, contextMenuIconName(options), &targets, error) &&
           applyManagedIcons(targets, false, error);
}

QByteArray markOwned(const QByteArray &body, const QString &owner)
{
    const QByteArray hash = QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex();
    return QByteArray(ownershipPrefix) + hash + " owner=" + owner.toLatin1() + '\n' + body;
}

bool readOwnedFile(const QString &path, QString *owner, QByteArray *body, QString *error)
{
    QFile existing(path);
    if (!existing.exists()) {
        return true;
    }
    if (!existing.open(QIODevice::ReadOnly)) {
        *error = existing.errorString();
        return false;
    }
    const QByteArray contents = existing.readAll();
    const qsizetype newline = contents.indexOf('\n');
    if (newline < 0 || !contents.startsWith(ownershipPrefix)) {
        *error = QCoreApplication::translate("OsIntegration", "A file with that name is not owned by KetupaView.");
        return false;
    }
    const QByteArray identity = contents.mid(sizeof(ownershipPrefix) - 1,
                                              newline - (sizeof(ownershipPrefix) - 1));
    const qsizetype separator = identity.indexOf(" owner=");
    if (separator < 0) {
        *error = QCoreApplication::translate("OsIntegration", "The KetupaView integration ownership marker is invalid.");
        return false;
    }
    const QByteArray expected = identity.left(separator);
    const QByteArray fileBody = contents.mid(newline + 1);
    if (expected != QCryptographicHash::hash(fileBody, QCryptographicHash::Sha256).toHex()) {
        *error = QCoreApplication::translate("OsIntegration", "A KetupaView integration file was edited; it was left unchanged.");
        return false;
    }
    *owner = QString::fromLatin1(identity.mid(separator + 7));
    *body = fileBody;
    return true;
}

bool isOwnedAndUnmodified(const QString &path, const QString &owner, QString *error)
{
    if (!QFileInfo::exists(path)) {
        return true;
    }
    QString foundOwner;
    QByteArray body;
    if (!readOwnedFile(path, &foundOwner, &body, error)) {
        return false;
    }
    Q_UNUSED(body);
    if (foundOwner != owner) {
        *error = QCoreApplication::translate("OsIntegration", "This integration file belongs to a different KetupaView installation.");
        return false;
    }
    return true;
}

bool writeOwned(const QString &path, const QByteArray &body, QFileDevice::Permissions permissions,
                const QString &owner, QString *error)
{
    if (!isOwnedAndUnmodified(path, owner, error)) {
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        *error = QCoreApplication::translate("OsIntegration", "Cannot create the user integration directory.");
        return false;
    }
    QSaveFile file(path);
    const QByteArray contents = markOwned(body, owner);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        *error = file.errorString();
        return false;
    }
#ifndef Q_OS_WIN
    if (!QFile::setPermissions(path, permissions)) {
        *error = QCoreApplication::translate("OsIntegration", "Cannot set integration file permissions.");
        return false;
    }
#else
    Q_UNUSED(permissions);
#endif
    return true;
}

bool removeOwned(const QString &path, const QString &owner, QString *error)
{
    if (!QFileInfo::exists(path)) {
        return true;
    }
    if (!isOwnedAndUnmodified(path, owner, error)) {
        return false;
    }
    if (!QFile::remove(path)) {
        *error = QCoreApplication::translate("OsIntegration", "Cannot remove the owned integration file.");
        return false;
    }
    return true;
}

QString serviceMenuBody(IntegrationFeature feature, const IntegrationOptions &options,
                        const Catalog &catalog)
{
    QStringList mimeTypes = groupMimes(feature, catalog);
    QString body = QStringLiteral("[Desktop Entry]\nType=Service\n") +
                   QStringLiteral("X-KDE-ServiceTypes=KonqPopupMenu/Plugin\nMimeType=") +
                   mimeTypes.join(QLatin1Char(';')) + QStringLiteral(";\n") +
                   QStringLiteral("Actions=ViewWithKetupaView;\n\n") +
                   QStringLiteral("[Desktop Action ViewWithKetupaView]\nName=") +
                   QCoreApplication::translate("OsIntegration", "View with KetupaView") + QLatin1Char('\n') +
                   QStringLiteral("Icon=") + contextMenuIconName(options) + QStringLiteral("\nExec=") +
                   desktopQuote(launcherPath(options)) + QStringLiteral(" -- %F\n");
    Q_UNUSED(feature);
    return body;
}

QString nautilusScriptBody(const IntegrationOptions &options, const Catalog &catalog,
                           const QSet<IntegrationFeature> &enabled)
{
    QStringList imageCases;
    for (const QString &extension : catalog.imageExtensions) {
        imageCases.append(extension.toLower());
    }
    const bool imageEnabled = enabled.contains(IntegrationFeature::ImageAndCbzContextMenu);
    const bool archiveEnabled = enabled.contains(IntegrationFeature::ZipAnd7zContextMenu);
    const bool foldersEnabled = enabled.contains(IntegrationFeature::FolderContextMenu);
    QStringList archiveCases;
    for (const QString &extension : catalog.archiveExtensions) {
        archiveCases.append(extension.toLower());
    }
    QString script = QStringLiteral("#!/bin/sh\nset -eu\n") +
        QStringLiteral("# Generated by KetupaView. The ownership/hash header is added by the app.\n") +
        QStringLiteral("selected=\n") +
        QStringLiteral("if [ -n \"${NAUTILUS_SCRIPT_SELECTED_FILE_PATHS:-}\" ]; then\n") +
        QStringLiteral("    IFS= read -r selected <<EOF\n${NAUTILUS_SCRIPT_SELECTED_FILE_PATHS}\nEOF\n") +
        QStringLiteral("elif [ \"$#\" -gt 0 ]; then\n    selected=$1\n") +
        QStringLiteral("else\n    echo ") +
        shellQuote(QCoreApplication::translate("OsIntegration", "KetupaView needs a local file or folder selection.")) +
        QStringLiteral(" >&2\n    exit 2\nfi\n") +
        QStringLiteral("[ -n \"$selected\" ] || exit 2\n") +
        QStringLiteral("if [ -d \"$selected\" ]; then\n") +
        QStringLiteral("    group=folders\n") +
        QStringLiteral("else\n    name=${selected##*/}\n    extension=${name##*.}\n") +
        QStringLiteral("    extension=$(printf '%s' \"$extension\" | tr '[:upper:]' '[:lower:]')\n") +
        QStringLiteral("    case \"$extension\" in ") + archiveCases.join(QLatin1Char('|')) +
        QStringLiteral(") group=archives ;;\n") +
        QStringLiteral("        ") + imageCases.join(QLatin1Char('|')) +
        QStringLiteral(") group=images ;;\n        *) group=unsupported ;;\n    esac\nfi\n") +
        QStringLiteral("case \"$group\" in\n") +
        QStringLiteral("    images) [ \"") + (imageEnabled ? QStringLiteral("1") : QStringLiteral("0")) + QStringLiteral("\" = 1 ] || exit 3 ;;\n") +
        QStringLiteral("    archives) [ \"") + (archiveEnabled ? QStringLiteral("1") : QStringLiteral("0")) + QStringLiteral("\" = 1 ] || exit 3 ;;\n") +
        QStringLiteral("    folders) [ \"") + (foldersEnabled ? QStringLiteral("1") : QStringLiteral("0")) + QStringLiteral("\" = 1 ] || exit 3 ;;\n") +
        QStringLiteral("    *) echo ") +
        shellQuote(QCoreApplication::translate("OsIntegration", "This selection type is not enabled.")) +
        QStringLiteral(" >&2; exit 3 ;;\nesac\nexec ") +
        shellQuote(launcherPath(options)) + QStringLiteral(" -- \"$selected\"\n");
    return script;
}

bool nautilusFeatureEnabled(const QString &path, IntegrationFeature feature)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray script = file.readAll();
    QByteArray match;
    if (feature == IntegrationFeature::ImageAndCbzContextMenu) {
        match = "images) [ \"1\" = 1 ]";
    } else if (feature == IntegrationFeature::ZipAnd7zContextMenu) {
        match = "archives) [ \"1\" = 1 ]";
    } else if (feature == IntegrationFeature::FolderContextMenu) {
        match = "folders) [ \"1\" = 1 ]";
    }
    return !match.isEmpty() && script.contains(match);
}

QString appImageDesktopPath(const IntegrationOptions &options)
{
    const QByteArray hash = QCryptographicHash::hash(launcherPath(options).toUtf8(),
                                                     QCryptographicHash::Sha256).toHex().left(12);
    return options.dataHome + QStringLiteral("/applications/ketupaview-user-") +
           QString::fromLatin1(hash) + QStringLiteral(".desktop");
}

QString appImageIconName(const IntegrationOptions &options)
{
    return QFileInfo(appImageDesktopPath(options)).completeBaseName();
}

bool refreshUserApplicationCache(const IntegrationOptions &options, QString *error)
{
    const QString updater = QStandardPaths::findExecutable(QStringLiteral("update-desktop-database"));
    if (updater.isEmpty()) {
        return true;
    }
    QProcess process;
    process.start(updater, {options.dataHome + QStringLiteral("/applications")});
    if (!process.waitForStarted(3000) || !process.waitForFinished(10000) ||
        process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        *error = QCoreApplication::translate(
            "OsIntegration", "The user desktop-entry cache could not be refreshed; restart the desktop session if Open With does not show KetupaView.");
        return false;
    }
    return true;
}

QString launcherFromDesktopBody(const QByteArray &body)
{
    // An array, not a pointer: sizeof must measure the key, not a char*.
    static constexpr char prefix[] = "X-KetupaView-Launcher=";
    for (const QByteArray &line : body.split('\n')) {
        if (line.startsWith(prefix)) {
            return QString::fromUtf8(QByteArray::fromBase64(
                line.mid(sizeof(prefix) - 1),
                QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors));
        }
    }
    return {};
}

QVector<QString> staleAppImageDesktopEntries(const IntegrationOptions &options)
{
    QVector<QString> stale;
    const QString applications = options.dataHome + QStringLiteral("/applications");
    const QString currentOwner = ownerIdentity(options);
    const QDir directory(applications);
    for (const QString &name : directory.entryList({QStringLiteral("ketupaview-user-*.desktop")},
                                                    QDir::Files)) {
        const QString path = directory.filePath(name);
        QString error;
        QString owner;
        QByteArray body;
        if (!readOwnedFile(path, &owner, &body, &error) || owner == currentOwner) {
            continue;
        }
        const QString oldLauncher = launcherFromDesktopBody(body);
        if (!oldLauncher.isEmpty() && !QFileInfo::exists(oldLauncher)) {
            stale.append(path);
        }
    }
    return stale;
}

bool removeStaleAppImageDesktopEntries(const IntegrationOptions &options, QString *error)
{
    const QString currentOwner = ownerIdentity(options);
    for (const QString &path : staleAppImageDesktopEntries(options)) {
        QString owner;
        QByteArray body;
        if (!readOwnedFile(path, &owner, &body, error) || owner == currentOwner) {
            return false;
        }
        QVector<ManagedIconTarget> icons;
        if (!prepareManagedIcons(options, QFileInfo(path).completeBaseName(), &icons, error)) {
            return false;
        }
        if (!removeOwned(path, owner, error) || !applyManagedIcons(icons, false, error)) {
            return false;
        }
    }
    return true;
}

bool writeAppImageAssociation(const IntegrationOptions &options, const Catalog &catalog,
                              bool enabled, QString *error)
{
    const QString desktopPath = appImageDesktopPath(options);
    const QString iconName = appImageIconName(options);
    QVector<ManagedIconTarget> icons;
    // Validate all installed sizes, including any legacy full-resolution
    // copies, before modifying desktop registration or other integration.
    if (!prepareManagedIcons(options, iconName, &icons, error)) {
        return false;
    }
    if (!enabled) {
        if (QFileInfo::exists(desktopPath) &&
            !isOwnedAndUnmodified(desktopPath, ownerIdentity(options), error)) {
            return false;
        }
        if (!removeOwned(desktopPath, ownerIdentity(options), error) ||
            !applyManagedIcons(icons, false, error)) {
            return false;
        }
        return refreshUserApplicationCache(options, error);
    }
    if (!removeStaleAppImageDesktopEntries(options, error)) {
        return false;
    }
    if (QFileInfo::exists(desktopPath) &&
        !isOwnedAndUnmodified(desktopPath, ownerIdentity(options), error)) {
        return false;
    }
    QVector<QString> createdIcons;
    if (!applyManagedIcons(icons, true, error, &createdIcons)) {
        for (const QString &path : createdIcons) {
            QFile::remove(path);
        }
        return false;
    }
    const QString launcher = launcherPath(options);
    QStringList mimeTypes = catalog.associationMimes;
    const QByteArray body = (QStringLiteral("[Desktop Entry]\nType=Application\nName=KetupaView\n") +
        QStringLiteral("Comment=Image viewer\nExec=") + desktopQuote(launcher) +
        QStringLiteral(" %F\nIcon=") + iconName +
        // Match Qt/XCB WM_CLASS ("AppRun.ketupaview", "KetupaView") on Plasma.
        // The desktop file uses a per-launcher hash, so Plasma cannot infer
        // this association from the desktop entry's filename alone.
        QStringLiteral("\nStartupWMClass=KetupaView\nX-KetupaView-Launcher=") +
        QString::fromLatin1(launcher.toUtf8().toBase64(QByteArray::Base64UrlEncoding |
                                                       QByteArray::OmitTrailingEquals)) +
        QStringLiteral("\nTerminal=false\nCategories=Graphics;Viewer;\nMimeType=") +
        mimeTypes.join(QLatin1Char(';')) + QStringLiteral(";\n")).toUtf8();
    const bool written = writeOwned(desktopPath, body, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                    QFileDevice::ReadGroup | QFileDevice::ReadOther,
                                    ownerIdentity(options), error);
    if (!written) {
        // Only roll back names that were absent before registration; do not
        // touch any verified, pre-existing icon or user-managed file.
        for (const QString &path : createdIcons) {
            QFile::remove(path);
        }
        return false;
    }
    return refreshUserApplicationCache(options, error);
}

IntegrationState stateFor(IntegrationFeature feature, IntegrationStatus status, bool enabled,
                          bool canModify, const QString &explanation)
{
    return {feature, status, enabled, canModify, explanation};
}

QVector<IntegrationFeature> contextFeatures()
{
    return {IntegrationFeature::ImageAndCbzContextMenu,
            IntegrationFeature::ZipAnd7zContextMenu,
            IntegrationFeature::FolderContextMenu};
}

} // namespace

QVector<IntegrationState> inspectLinuxIntegrations(const IntegrationOptions &options)
{
    const Catalog catalog = readCatalog();
    const bool sandboxed = options.flatpak || options.snap;
    const bool launcherAvailable = !launcherPath(options).isEmpty();
    QVector<IntegrationState> states;
    if (options.flatpak || options.snap) {
        const IntegrationStatus status = IntegrationStatus::Unsupported;
        const QString explanation = options.flatpak
            ? QCoreApplication::translate("OsIntegration", "No Flatpak application ID or package-exported handler metadata has been approved for this build.")
            : QCoreApplication::translate("OsIntegration", "Snap package metadata is not shipped; this build does not claim a confined Snap handler.");
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation, status, false, false,
                               explanation));
    } else if (!options.appImage && options.packageManagedDesktop) {
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
                               IntegrationStatus::PackageManaged, true, false,
                               QCoreApplication::translate("OsIntegration", "The package owns the Open With desktop entry; KetupaView does not change the default app.")));
    } else {
        const QString path = appImageDesktopPath(options);
        const bool exists = QFileInfo::exists(path);
        QString error;
        const bool owned = exists && isOwnedAndUnmodified(path, ownerIdentity(options), &error);
        const bool canModify = launcherAvailable && !sandboxed;
        const QVector<QString> staleAppImageEntries = staleAppImageDesktopEntries(options);
        states.append(stateFor(IntegrationFeature::ImageAndCbzAssociation,
            exists && !owned ? IntegrationStatus::Conflict :
            exists ? IntegrationStatus::Enabled :
            !staleAppImageEntries.isEmpty() ? IntegrationStatus::NeedsRepair :
            canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported,
            exists && owned, canModify,
            exists && !owned ? error : !launcherAvailable
                ? QCoreApplication::translate("OsIntegration", "The application launcher could not be located.")
                : !staleAppImageEntries.isEmpty()
                    ? QCoreApplication::translate("OsIntegration", "A moved AppImage registration was found; enabling this entry will replace only its stale owned files.")
                : QCoreApplication::translate("OsIntegration", "Registers an Open With candidate only; it never sets the default app.")));
    }

    for (IntegrationFeature feature : contextFeatures()) {
        if (sandboxed) {
            const bool snapNeedsApproval = options.snap;
            states.append(stateFor(feature, snapNeedsApproval ? IntegrationStatus::NeedsPermission
                                                              : IntegrationStatus::Unsupported,
                                   false, false,
                                   options.flatpak
                                       ? QCoreApplication::translate("OsIntegration", "Host metadata paths and narrow writable permissions have not been verified for Flatpak.")
                                       : QCoreApplication::translate("OsIntegration", "Strict Snap confinement does not grant host menu writes; personal-files access needs store approval.")));
            continue;
        }
        const QString dolphin = options.dataHome + QStringLiteral("/kio/servicemenus/") +
                                featureDesktopName(feature);
        const QString nautilus = nautilusScriptPath(options);
        const bool dolphinExists = QFileInfo::exists(dolphin);
        const bool nautilusExists = QFileInfo::exists(nautilus);
        QString error;
        const bool dolphinOwned = dolphinExists && isOwnedAndUnmodified(dolphin, ownerIdentity(options), &error);
        QString scriptError;
        const bool nautilusOwned = nautilusExists &&
                                   isOwnedAndUnmodified(nautilus, ownerIdentity(options), &scriptError);
        const bool scriptFeature = nautilusExists && nautilusOwned &&
                                   nautilusFeatureEnabled(nautilus, feature);
        const bool any = dolphinExists || scriptFeature;
        const bool conflict = (dolphinExists && !dolphinOwned) || (nautilusExists && !nautilusOwned);
        const bool partial = any && !(dolphinExists && scriptFeature);
        const bool canModify = launcherAvailable;
        const QString explanation = conflict ? (!error.isEmpty() ? error : scriptError)
            : partial ? QCoreApplication::translate("OsIntegration", "One file-manager registration is missing; use repair by toggling this option off and on.")
            : QCoreApplication::translate("OsIntegration", "Adds per-user Dolphin and Nautilus menu actions; Nautilus actions appear under Scripts.");
        states.append(stateFor(feature, conflict ? IntegrationStatus::Conflict
            : partial ? IntegrationStatus::NeedsRepair
            : any ? IntegrationStatus::Enabled
            : canModify ? IntegrationStatus::Available : IntegrationStatus::Unsupported,
            any && !conflict, canModify && !conflict, explanation));
    }
    return states;
}

QVector<IntegrationResult> applyLinuxIntegrations(const IntegrationOptions &options,
                                                   const QVector<IntegrationRequest> &requests)
{
    const Catalog catalog = readCatalog();
    QMap<IntegrationFeature, bool> desired;
    for (const IntegrationState &state : inspectLinuxIntegrations(options)) {
        desired.insert(state.feature, state.enabled);
    }
    for (const IntegrationRequest &request : requests) {
        desired.insert(request.feature, request.enabled);
    }
    QVector<IntegrationResult> results;
    // Validate every shared XDG target before making any changes. In particular,
    // do not install a Dolphin file from one copy and then discover that the
    // common Nautilus script belongs to a different KetupaView executable.
    if (!options.flatpak && !options.snap && !launcherPath(options).isEmpty()) {
        QString conflict;
        const QString nautilusPath = nautilusScriptPath(options);
        for (const IntegrationRequest &request : requests) {
            if (request.feature == IntegrationFeature::ImageAndCbzAssociation) {
                continue;
            }
            const QString menuPath = options.dataHome + QStringLiteral("/kio/servicemenus/") +
                                     featureDesktopName(request.feature);
            if ((QFileInfo::exists(menuPath) &&
                 !isOwnedAndUnmodified(menuPath, ownerIdentity(options), &conflict)) ||
                (QFileInfo::exists(nautilusPath) &&
                 !isOwnedAndUnmodified(nautilusPath, ownerIdentity(options), &conflict))) {
                break;
            }
        }
        if (!conflict.isEmpty()) {
            for (const IntegrationRequest &request : requests) {
                results.append({request.feature, false, conflict});
            }
            return results;
        }
    }
    const bool contextsChanged = std::any_of(requests.cbegin(), requests.cend(), [](const auto &request) {
        return request.feature != IntegrationFeature::ImageAndCbzAssociation;
    });
    bool desiredContextEnabled = false;
    for (IntegrationFeature feature : contextFeatures()) {
        desiredContextEnabled = desiredContextEnabled || desired.value(feature);
    }
    bool contextIconReady = true;
    QString contextIconError;
    if (contextsChanged && desiredContextEnabled && !options.flatpak && !options.snap) {
        contextIconReady = ensureContextMenuIcon(options, &contextIconError);
    }
    bool contextOperationsSucceeded = contextIconReady;
    for (const IntegrationRequest &request : requests) {
        QString error;
        bool success = false;
        if (request.feature == IntegrationFeature::ImageAndCbzAssociation) {
            if (options.flatpak || options.snap || (!options.appImage && options.packageManagedDesktop)) {
                error = QCoreApplication::translate("OsIntegration", "File-handler metadata is managed by the package or sandbox policy.");
            } else if (launcherPath(options).isEmpty()) {
                error = QCoreApplication::translate("OsIntegration", "The application launcher could not be located.");
            } else {
                success = writeAppImageAssociation(options, catalog, request.enabled, &error);
            }
        } else if (!contextIconReady) {
            error = contextIconError;
        } else if (options.flatpak || options.snap) {
            error = QCoreApplication::translate("OsIntegration", "Host file-manager integration is not available for this sandbox package.");
        } else if (launcherPath(options).isEmpty()) {
            error = QCoreApplication::translate("OsIntegration", "The application launcher could not be located.");
        } else {
            const QString path = options.dataHome + QStringLiteral("/kio/servicemenus/") +
                                 featureDesktopName(request.feature);
            if (request.enabled) {
                success = writeOwned(path, serviceMenuBody(request.feature, options, catalog).toUtf8(),
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                    QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                    QFileDevice::ExeOther, ownerIdentity(options), &error);
            } else {
                success = removeOwned(path, ownerIdentity(options), &error);
            }
        }
        if (request.feature != IntegrationFeature::ImageAndCbzAssociation && !success) {
            contextOperationsSucceeded = false;
        }
        results.append({request.feature, success, error});
    }

    if (contextsChanged && contextIconReady && !options.flatpak && !options.snap &&
        !launcherPath(options).isEmpty()) {
        QSet<IntegrationFeature> enabled;
        for (IntegrationFeature feature : contextFeatures()) {
            if (desired.value(feature)) {
                enabled.insert(feature);
            }
        }
        const QString path = nautilusScriptPath(options);
        QString error;
        const bool success = enabled.isEmpty()
            ? removeOwned(path, ownerIdentity(options), &error)
            : writeOwned(path, nautilusScriptBody(options, catalog, enabled).toUtf8(),
                QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                QFileDevice::ExeOther, ownerIdentity(options), &error);
        if (!success) {
            contextOperationsSucceeded = false;
            const auto changed = std::find_if(requests.cbegin(), requests.cend(), [](const auto &request) {
                return request.feature != IntegrationFeature::ImageAndCbzAssociation;
            });
            if (changed != requests.cend()) {
                results.append({changed->feature, false, error});
            }
        }
    }
    if (contextsChanged && !desiredContextEnabled && contextOperationsSucceeded &&
        !options.flatpak && !options.snap) {
        QString error;
        if (!removeContextMenuIcon(options, &error)) {
            const auto changed = std::find_if(requests.cbegin(), requests.cend(), [](const auto &request) {
                return request.feature != IntegrationFeature::ImageAndCbzAssociation;
            });
            if (changed != requests.cend()) {
                results.append({changed->feature, false, error});
            }
        }
    }
    return results;
}

} // namespace ketupaview::platform
