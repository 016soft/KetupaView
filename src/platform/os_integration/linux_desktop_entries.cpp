#include "linux_desktop_entries.h"

#include "linux_managed_icons.h"
#include "linux_owned_files.h"

#include "../../i18n/system_text.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>

namespace ketupaview::platform::linux_detail {
namespace {

// Shown by file managers and desktops, so they follow the system language.
constexpr const char *ViewWithKetupaView = QT_TRANSLATE_NOOP("OsIntegration", "View with KetupaView");
constexpr const char *ApplicationComment =
    QT_TRANSLATE_NOOP("OsIntegration", "Image viewer with folder and archive navigation");

// `key=English` followed by `key[language]=translation` for each translated
// language; the desktop environment picks the one for its locale.
QString localizedDesktopKey(const QString &key, const char *sourceText)
{
    QString lines = key + QLatin1Char('=') + QString::fromUtf8(sourceText) + QLatin1Char('\n');
    for (const auto &translation : ketupaview::i18n::translationsOf("OsIntegration", sourceText)) {
        lines += key + QLatin1Char('[') + translation.language + QStringLiteral("]=") +
                 translation.text + QLatin1Char('\n');
    }
    return lines;
}

} // namespace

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

QStringList groupMimes(IntegrationFeature feature, const IntegrationCatalog &catalog)
{
    if (feature == IntegrationFeature::ImageAndCbzContextMenu) {
        return catalog.imageMimes;
    }
    if (feature == IntegrationFeature::ZipAnd7zContextMenu) {
        return catalog.archiveMimes;
    }
    return {QStringLiteral("inode/directory")};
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

QString nautilusScriptPath(const IntegrationOptions &options)
{
    const QString scriptsDirectory = options.dataHome + QStringLiteral("/nautilus/scripts");
    const QString currentOwner = ownerIdentity(options);
    const QDir directory(scriptsDirectory);
    QString otherInstallation;
    for (const QString &name : directory.entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString candidate = directory.filePath(name);
        const QString owner = ownerFromHeader(candidate);
        if (owner == currentOwner) {
            return candidate;
        }
        if (!owner.isEmpty() && otherInstallation.isEmpty()) {
            otherInstallation = candidate;
        }
    }
    if (!otherInstallation.isEmpty()) {
        return otherInstallation;
    }
    // Nautilus shows the script's file name, which has only one language.
    const QString displayName =
        ketupaview::i18n::translateForSystem("OsIntegration", ViewWithKetupaView);
    return scriptsDirectory + QLatin1Char('/') + displayName;
}

namespace {

// Reads a value written by desktopQuote() at the start of `text`.
QString unquoteDesktopValue(QStringView text)
{
    if (!text.startsWith(QLatin1Char('"'))) {
        const qsizetype space = text.indexOf(QLatin1Char(' '));
        return (space < 0 ? text : text.left(space)).toString();
    }
    QString value;
    for (qsizetype index = 1; index < text.size(); ++index) {
        const QChar character = text.at(index);
        if (character == QLatin1Char('"')) {
            return value;
        }
        if (character == QLatin1Char('\\') && index + 1 < text.size()) {
            value.append(text.at(++index));
        } else if (character == QLatin1Char('%') && index + 1 < text.size() &&
                   text.at(index + 1) == QLatin1Char('%')) {
            value.append(QLatin1Char('%'));
            ++index;
        } else {
            value.append(character);
        }
    }
    return {};
}

// Reads a value written by shellQuote() at the start of `text`: single-quoted
// runs joined by '\'' for each embedded quote.
QString unquoteShellValue(QStringView text)
{
    QString value;
    qsizetype index = 0;
    while (index < text.size() && text.at(index) == QLatin1Char('\'')) {
        const qsizetype end = text.indexOf(QLatin1Char('\''), index + 1);
        if (end < 0) {
            return {};
        }
        value.append(text.mid(index + 1, end - index - 1));
        index = end + 1;
        if (text.mid(index).startsWith(QStringLiteral("\\''"))) {
            value.append(QLatin1Char('\''));
            index += 2;
        } else {
            break;
        }
    }
    return value;
}

} // namespace

ContextMenuLauncher contextMenuLauncher(const QByteArray &body)
{
    ContextMenuLauncher launcher;
    if (body.contains(QByteArray("flatpak run --file-forwarding ") + flatpakApplicationId)) {
        launcher.flatpak = true;
        return launcher;
    }
    for (const QByteArray &rawLine : body.split('\n')) {
        const QString line = QString::fromUtf8(rawLine);
        if (line.startsWith(QStringLiteral("Exec="))) {
            launcher.path = unquoteDesktopValue(QStringView(line).mid(5));
        } else if (line.startsWith(QStringLiteral("exec "))) {
            launcher.path = unquoteShellValue(QStringView(line).mid(5));
        }
    }
    return launcher;
}

QString serviceMenuBody(IntegrationFeature feature, const IntegrationOptions &options,
                        const IntegrationCatalog &catalog)
{
    QStringList mimeTypes = groupMimes(feature, catalog);
    // Host file managers cannot execute /app/bin paths. Use Flatpak's
    // exported application ID and document-portal forwarding for selections.
    const QString icon = options.flatpak
        ? QString::fromLatin1(flatpakApplicationId) : contextMenuIconName(options);
    const QString command = options.flatpak
        ? QStringLiteral("flatpak run --file-forwarding ") +
              QString::fromLatin1(flatpakApplicationId) +
              QStringLiteral(" -- @@ %F @@")
        : desktopQuote(launcherPath(options)) + QStringLiteral(" -- %F");
    QString body = QStringLiteral("[Desktop Entry]\nType=Service\n") +
                   QStringLiteral("X-KDE-ServiceTypes=KonqPopupMenu/Plugin\nMimeType=") +
                   mimeTypes.join(QLatin1Char(';')) + QStringLiteral(";\n") +
                   QStringLiteral("Actions=ViewWithKetupaView;\n\n") +
                   QStringLiteral("[Desktop Action ViewWithKetupaView]\n") +
                   localizedDesktopKey(QStringLiteral("Name"), ViewWithKetupaView) +
                   QStringLiteral("Icon=") + icon + QStringLiteral("\nExec=") +
                   command + QLatin1Char('\n');
    Q_UNUSED(feature);
    return body;
}

QString nautilusScriptBody(const IntegrationOptions &options, const IntegrationCatalog &catalog,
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
        shellQuote(ketupaview::i18n::translateForSystem(
            "OsIntegration", QT_TRANSLATE_NOOP("OsIntegration", "KetupaView needs a local file or folder selection."))) +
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
        shellQuote(ketupaview::i18n::translateForSystem(
            "OsIntegration", QT_TRANSLATE_NOOP("OsIntegration", "This selection type is not enabled."))) +
        QStringLiteral(" >&2; exit 3 ;;\nesac\nexec ") +
        (options.flatpak
             ? QStringLiteral("flatpak run --file-forwarding ") +
                   QString::fromLatin1(flatpakApplicationId) +
                   QStringLiteral(" -- @@ \"$selected\" @@\n")
             : shellQuote(launcherPath(options)) + QStringLiteral(" -- \"$selected\"\n"));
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
        if (!prepareManagedIcons(options, QFileInfo(path).completeBaseName(),
                                 existsOwnedAndUnmodified(path, owner), &icons, error)) {
            return false;
        }
        if (!removeOwned(path, owner, error) || !applyManagedIcons(icons, false, error)) {
            return false;
        }
    }
    return true;
}

bool writeAppImageAssociation(const IntegrationOptions &options, const IntegrationCatalog &catalog,
                              bool enabled, QString *error)
{
    const QString desktopPath = appImageDesktopPath(options);
    const QString iconName = appImageIconName(options);
    QVector<ManagedIconTarget> icons;
    // Validate all installed sizes, including any legacy full-resolution
    // copies, before modifying desktop registration or other integration.
    // Icons from an older artwork are ours while our own entry still exists.
    if (!prepareManagedIcons(options, iconName,
                             existsOwnedAndUnmodified(desktopPath, ownerIdentity(options)),
                             &icons, error)) {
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
        localizedDesktopKey(QStringLiteral("Comment"), ApplicationComment) +
        QStringLiteral("Exec=") + desktopQuote(launcher) +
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

} // namespace ketupaview::platform::linux_detail
