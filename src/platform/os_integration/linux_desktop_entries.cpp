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

constexpr const char *ApplicationComment =
    QT_TRANSLATE_NOOP("OsIntegration", "Image viewer with folder and archive navigation");

} // namespace

QString localizedDesktopKey(const QString &key, const char *sourceText)
{
    QString lines = key + QLatin1Char('=') + QString::fromUtf8(sourceText) + QLatin1Char('\n');
    for (const auto &translation : ketupaview::i18n::translationsOf("OsIntegration", sourceText)) {
        lines += key + QLatin1Char('[') + translation.language + QStringLiteral("]=") +
                 translation.text + QLatin1Char('\n');
    }
    return lines;
}

QString keyFileEscape(QString value)
{
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    value.replace(QLatin1Char('\t'), QStringLiteral("\\t"));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return value;
}

QString keyFileUnescape(QStringView value)
{
    QString result;
    result.reserve(value.size());
    for (qsizetype index = 0; index < value.size(); ++index) {
        const QChar character = value.at(index);
        if (character != QLatin1Char('\\') || index + 1 >= value.size()) {
            result.append(character);
            continue;
        }
        const QChar next = value.at(++index);
        switch (next.unicode()) {
        case u'\\': result.append(QLatin1Char('\\')); break;
        case u's': result.append(QLatin1Char(' ')); break;
        case u'n': result.append(QLatin1Char('\n')); break;
        case u't': result.append(QLatin1Char('\t')); break;
        case u'r': result.append(QLatin1Char('\r')); break;
        // Not a key-file escape: kept, so files written before the
        // key-file escaping (a single "\$") still read back.
        default: result.append(QLatin1Char('\\')).append(next); break;
        }
    }
    return result;
}

QString desktopEscape(QString value)
{
    // The Exec quoting rules inside a double-quoted argument...
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    value.replace(QLatin1Char('`'), QStringLiteral("\\`"));
    value.replace(QLatin1Char('$'), QStringLiteral("\\$"));
    value.replace(QLatin1Char('%'), QStringLiteral("%%"));
    // ...then the string escapes of the key file, applied first by readers:
    // GLib rejects a value with "\$" or "\"" outright (the spec writes a
    // literal backslash in a quoted argument as four backslashes).
    return keyFileEscape(value);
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

namespace {

// Reads a double-quoted Exec argument (desktopQuote() after the key-file
// unescaping) at the start of `text`; an unquoted one ends at a space.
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
            const QString value = keyFileUnescape(QStringView(line).mid(5));
            // A Nemo action runs its Exec through a shell-style parser, so
            // it holds a single-quoted launcher (%% for a literal percent).
            launcher.path = value.startsWith(QLatin1Char('\''))
                ? unquoteShellValue(value).replace(QStringLiteral("%%"), QStringLiteral("%"))
                : unquoteDesktopValue(value);
        } else if (line.startsWith(QStringLiteral("exec "))) {
            launcher.path = unquoteShellValue(QStringView(line).mid(5));
        }
    }
    return launcher;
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
        QStringLiteral(" -- %F\nIcon=") + iconName +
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
