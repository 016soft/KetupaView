#include "platform/os_integration/integration_catalog.h"
#include "platform/os_integration/integration_manager.h"
#include "platform/os_integration/key_file_writer.h"
#include "platform/os_integration/linux_desktop_entries.h"
#include "platform/os_integration/linux_external_entries.h"
#include "platform/os_integration/windows_registry.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QSettings>
#include <QResource>
#include <QTemporaryDir>
#include <QTextStream>

#include <algorithm>
#include <array>

using namespace ketupaview::platform;

namespace {

// A launcher as a Desktop Entry Exec line holds it: quoted, then key-file
// escaped, as KeyFileWriter writes it.
QString execLineArgument(const QString &path)
{
    using namespace ketupaview::platform::linux_detail;
    return KeyFileWriter::escapeValue(desktopExecQuote(path));
}

constexpr std::array<int, 11> iconSizes = {16, 22, 24, 32, 48, 64, 96, 128, 256, 512, 1024};

QString themedIconPath(const QString &dataHome, const QString &iconName, int size)
{
    return dataHome + QStringLiteral("/icons/hicolor/%1x%1/apps/%2.png")
        .arg(size).arg(iconName);
}

bool pngHasExpectedSize(const QByteArray &bytes, int size)
{
    if (bytes.size() < 24 || !bytes.startsWith(QByteArray::fromHex("89504e470d0a1a0a")) ||
        bytes.mid(12, 4) != "IHDR") {
        return false;
    }
    const auto *data = reinterpret_cast<const unsigned char *>(bytes.constData());
    const auto readDimension = [data](int pos) {
        return (static_cast<quint32>(data[pos]) << 24) |
               (static_cast<quint32>(data[pos + 1]) << 16) |
               (static_cast<quint32>(data[pos + 2]) << 8) |
               static_cast<quint32>(data[pos + 3]);
    };
    return readDimension(16) == static_cast<quint32>(size) &&
           readDimension(20) == static_cast<quint32>(size);
}

bool allIconSizesMatch(const QString &dataHome, const QString &iconName)
{
    for (const int size : iconSizes) {
        QFile expected(QStringLiteral(":/integration/icons/%1x%1.png").arg(size));
        QFile installed(themedIconPath(dataHome, iconName, size));
        if (!expected.open(QIODevice::ReadOnly) || !installed.open(QIODevice::ReadOnly)) {
            return false;
        }
        const QByteArray png = expected.readAll();
        if (!pngHasExpectedSize(png, size) || png != installed.readAll()) {
            return false;
        }
    }
    return true;
}

bool noIconSizesRemain(const QString &dataHome, const QString &iconName)
{
    return std::all_of(iconSizes.cbegin(), iconSizes.cend(), [&](int size) {
        return !QFileInfo::exists(themedIconPath(dataHome, iconName, size));
    });
}

// Writes the same bytes at every managed size, as an AppImage built with an
// older artwork (or an unrelated program) would have left them.
bool stageIcons(const QString &dataHome, const QString &iconName, const QByteArray &bytes)
{
    for (const int size : iconSizes) {
        const QString path = themedIconPath(dataHome, iconName, size);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile icon(path);
        if (!icon.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            icon.write(bytes) != bytes.size()) {
            return false;
        }
    }
    return true;
}

bool iconSizesHoldBytes(const QString &dataHome, const QString &iconName, const QByteArray &bytes)
{
    return std::all_of(iconSizes.cbegin(), iconSizes.cend(), [&](int size) {
        QFile icon(themedIconPath(dataHome, iconName, size));
        return icon.open(QIODevice::ReadOnly) && icon.readAll() == bytes;
    });
}

// Read and closed at once: on Windows an open handle blocks the atomic
// replace of a file that a later step rewrites.
QByteArray readClosed(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool check(bool condition, const char *message)
{
    QTextStream stream(condition ? stdout : stderr);
    stream << (condition ? "PASS: " : "FAIL: ") << message << Qt::endl;
    return condition;
}

IntegrationState state(const IntegrationManager &manager, IntegrationFeature feature)
{
    for (const IntegrationState &item : manager.inspect()) {
        if (item.feature == feature) {
            return item;
        }
    }
    return {feature};
}

QVector<IntegrationResult> apply(IntegrationManager &manager,
                                std::initializer_list<IntegrationRequest> changes)
{
    return manager.apply(QVector<IntegrationRequest>(changes.begin(), changes.end()));
}

bool allSucceeded(const QVector<IntegrationResult> &results)
{
    for (const IntegrationResult &result : results) {
        if (!result.success) {
            QTextStream(stderr) << "integration error: " << result.diagnostic << Qt::endl;
            return false;
        }
    }
    return !results.isEmpty();
}

bool validateDesktopFile(const QString &path)
{
    const QString validator = QStandardPaths::findExecutable(QStringLiteral("desktop-file-validate"));
    if (validator.isEmpty()) {
        return true;
    }
    QProcess process;
    process.start(validator, {path});
    if (!process.waitForStarted(3000) || !process.waitForFinished(5000)) {
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QTextStream(stderr) << "desktop-file-validate: "
                           << process.readAllStandardError() << process.readAllStandardOutput()
                           << Qt::endl;
        return false;
    }
    return true;
}

bool validateShellFile(const QString &path)
{
#ifdef Q_OS_WIN
    Q_UNUSED(path);
    return true;
#else
    QProcess process;
    process.start(QStringLiteral("/bin/sh"), {QStringLiteral("-n"), path});
    return process.waitForStarted(3000) && process.waitForFinished(5000) &&
           process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
#endif
}

} // namespace

// Registry string data is not guaranteed to be NUL-terminated (a value can
// be written with any byte length), so it must be read by its length.
bool registryStringsUseTheDataLength()
{
    using ketupaview::platform::windows_detail::registryStringFromData;
    const auto utf16 = [](const QString &text) {
        return QByteArray(reinterpret_cast<const char *>(text.utf16()), text.size() * 2);
    };
    // Heap copies, so reading past the data is visible to AddressSanitizer.
    const QByteArray unterminated = utf16(QStringLiteral("abc"));
    const QByteArray terminated = utf16(QStringLiteral("abc")) + QByteArray(2, '\0');
    const QByteArray oddLength = utf16(QStringLiteral("ab")) + QByteArray(1, 'x');
    const QByteArray doubleTerminated = utf16(QStringLiteral("abc")) + QByteArray(4, '\0');
    bool ok = check(registryStringFromData(unterminated) == QStringLiteral("abc"),
                    "an unterminated registry string is read by its length");
    ok &= check(registryStringFromData(terminated) == QStringLiteral("abc") &&
                    registryStringFromData(doubleTerminated) == QStringLiteral("abc"),
                "registry string terminators are not part of the text");
    ok &= check(registryStringFromData(oddLength) == QStringLiteral("ab") &&
                    registryStringFromData({}).isEmpty(),
                "odd-length and empty registry data are read safely");
    return ok;
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Q_INIT_RESOURCE(ketupaview);
    if (!registryStringsUseTheDataLength()) {
        return 1;
    }
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    const QString dataHome = temporary.filePath(QStringLiteral("user data with spaces"));
    const QString executable = temporary.filePath(QStringLiteral("Ketupa View & ' $ 50%.exe"));
    if (!QFile::copy(QCoreApplication::applicationFilePath(), executable)) {
        QTextStream(stderr) << "could not create a path-with-spaces fixture" << Qt::endl;
        return 2;
    }
    QFile::setPermissions(executable, QFile::permissions(executable) |
                          QFileDevice::ExeOwner | QFileDevice::ReadOwner);
    IntegrationOptions options;
    options.dataHome = dataHome;
    options.executablePath = executable;
    options.forceFilesystemBackend = true;
    options.appImage = true;
    IntegrationManager manager(options);
    bool ok = true;

    const IntegrationState initialImages = state(manager, IntegrationFeature::ImageAndCbzContextMenu);
    ok &= check(initialImages.status == IntegrationStatus::Available && initialImages.canModify,
                "context actions start available but disabled");
    ok &= check(state(manager, IntegrationFeature::ZipAnd7zContextMenu).status ==
                    IntegrationStatus::Available &&
                state(manager, IntegrationFeature::FolderContextMenu).status ==
                    IntegrationStatus::Available,
                "three independent context groups are discoverable");

    const auto enabled = apply(manager, {
        {IntegrationFeature::ImageAndCbzContextMenu, true},
        {IntegrationFeature::FolderContextMenu, true}});
    ok &= check(allSucceeded(enabled), "image/CBZ and folder actions enable independently");
    ok &= check(state(manager, IntegrationFeature::ImageAndCbzContextMenu).enabled &&
                !state(manager, IntegrationFeature::ZipAnd7zContextMenu).enabled &&
                state(manager, IntegrationFeature::FolderContextMenu).enabled,
                "inspection reads current group state rather than stored preferences");

    const QString dolphinImages = dataHome + QStringLiteral("/kio/servicemenus/ketupaview-images-cbz.desktop");
    const QString dolphinFolders = dataHome + QStringLiteral("/kio/servicemenus/ketupaview-folders.desktop");
    const QString nautilus = dataHome + QStringLiteral("/nautilus/scripts/View with KetupaView");
    QFile imageMenu(dolphinImages);
    QFile script(nautilus);
    QByteArray imageMenuContents;
    if (imageMenu.open(QIODevice::ReadOnly)) {
        imageMenuContents = imageMenu.readAll();
        imageMenu.close();
    }
    ok &= check(!imageMenuContents.isEmpty() &&
                imageMenuContents.contains("application/vnd.comicbook+zip") &&
                imageMenuContents.contains("application/vnd.comicbook-rar") &&
                imageMenuContents.contains("image/heic") &&
                imageMenuContents.contains("image/heif") &&
                !imageMenuContents.contains("application/vnd.rar") &&
                !imageMenuContents.contains("application/zip"),
                "image service menu includes HEIC/HEIF and CBZ/CBR without general archive MIME types");
    ok &= check(imageMenuContents.contains("Type=Service") &&
                imageMenuContents.contains("X-KDE-ServiceTypes=KonqPopupMenu/Plugin") &&
                imageMenuContents.contains("[Desktop Action ViewWithKetupaView]") &&
                imageMenuContents.contains("Exec=\"") &&
                imageMenuContents.contains("Icon=ketupaview-menu-"),
                "Dolphin service menu follows KDE's Service/action format with a dedicated icon name");
    const QStringList contextIconNames = QDir(dataHome + QStringLiteral("/icons/hicolor/512x512/apps"))
        .entryList({QStringLiteral("ketupaview-menu-*.png")}, QDir::Files);
    const QString contextIconName = contextIconNames.size() == 1
        ? QFileInfo(contextIconNames.front()).completeBaseName() : QString();
    const bool contextIconMatchesResource = !contextIconName.isEmpty() &&
        imageMenuContents.contains((QStringLiteral("Icon=") + contextIconName).toUtf8()) &&
        allIconSizesMatch(dataHome, contextIconName);
    ok &= check(contextIconMatchesResource,
                "Dolphin icon is installed at every bundled hicolor size with the correct PNG");
    // An older AppImage wrote the large Qt icon into 512x512; on Plasma a
    // user could also copy that same icon into 256x256 as a workaround.
    // Re-enabling must migrate these known legacy bytes without a conflict.
    bool oldContextIconsStaged = !contextIconName.isEmpty();
    QFile oldContextResource(QStringLiteral(":/icons/ketupaview.png"));
    oldContextIconsStaged = oldContextIconsStaged &&
        oldContextResource.open(QIODevice::ReadOnly);
    if (oldContextIconsStaged) {
        const QByteArray legacyPng = oldContextResource.readAll();
        for (const int size : {256, 512}) {
            QFile oldIcon(themedIconPath(dataHome, contextIconName, size));
            if (!oldIcon.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
                oldIcon.write(legacyPng) != legacyPng.size()) {
                oldContextIconsStaged = false;
            }
        }
    }
    const bool contextIconsMigrated = oldContextIconsStaged &&
        allSucceeded(apply(manager, {{IntegrationFeature::FolderContextMenu, true}})) &&
        allIconSizesMatch(dataHome, contextIconName);
    ok &= check(contextIconsMigrated,
                "re-enabling Dolphin actions replaces old 256/512 icon copies with correctly sized PNGs");
#ifdef Q_OS_WIN
    ok &= check(QFileInfo(dolphinFolders).isFile() && QFileInfo(nautilus).isFile(),
                "Dolphin and Nautilus integration files were generated in the isolated test tree");
#else
    ok &= check(QFileInfo(dolphinFolders).isExecutable() && QFileInfo(nautilus).isExecutable(),
                "Dolphin service menu and Nautilus script have executable permissions");
#endif
    if (script.open(QIODevice::ReadOnly)) {
        const QByteArray body = script.readAll();
        script.close();
        ok &= check(body.contains("exec '") && body.contains("'\\''") &&
                    body.contains("' --context-menu -- \"$selected\"\n") &&
                    body.contains("\n# KetupaView context-menu groups: images folders\n") &&
                    !body.contains("exit 3"),
                    "Nautilus script quotes paths, records its groups and leaves the check to the app");
    } else {
        ok &= check(false, "Nautilus script was generated");
    }
    ok &= check(validateShellFile(nautilus), "generated Nautilus script passes the host shell syntax check");

    // A script written before the groups marker checked the group itself;
    // its state must still read correctly, and re-enabling upgrades it.
    bool priorScriptWritten = false;
    {
        const QByteArray owned = readClosed(nautilus);
        // The script keeps "#!/bin/sh" first; the ownership header is line 2.
        const qsizetype headerStart = owned.indexOf('\n') + 1;
        const qsizetype newline = owned.indexOf('\n', headerStart);
        const QByteArray header = owned.mid(headerStart, newline - headerStart);
        const qsizetype ownerStart = header.indexOf(" owner=");
        const QByteArray launcherLine = owned.mid(owned.indexOf("\nexec ") + 1);
        ok &= check(owned.startsWith("#!/bin/sh\n# KetupaView-OS-Integration v1 sha256="),
                    "a script keeps #!/bin/sh first, with the ownership header after it");
        if (newline >= 0 && ownerStart >= 0 && launcherLine.startsWith("exec '")) {
            const QByteArray owner = header.mid(ownerStart + 7);
            QByteArray oldBody =
                "#!/bin/sh\nset -eu\nselected=$1\ngroup=images\ncase \"$group\" in\n"
                "    images) [ \"1\" = 1 ] || exit 3 ;;\n"
                "    archives) [ \"0\" = 1 ] || exit 3 ;;\n"
                "    folders) [ \"1\" = 1 ] || exit 3 ;;\n"
                "    *) exit 3 ;;\nesac\n";
            oldBody += launcherLine.left(launcherLine.indexOf(" --context-menu")) +
                       " -- \"$selected\"\n";
            const QByteArray marker =
                "# KetupaView-OS-Integration v1 sha256=" +
                QCryptographicHash::hash(oldBody, QCryptographicHash::Sha256).toHex() +
                " owner=" + owner + '\n';
            QFile prior(nautilus);
            priorScriptWritten = prior.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                prior.write(marker + oldBody) == marker.size() + oldBody.size();
        }
    }
    ok &= check(priorScriptWritten &&
                state(manager, IntegrationFeature::ImageAndCbzContextMenu).enabled &&
                !state(manager, IntegrationFeature::ZipAnd7zContextMenu).enabled &&
                state(manager, IntegrationFeature::FolderContextMenu).enabled,
                "groups are read back from a script written before the groups marker");
    const bool repairedPriorScript = priorScriptWritten &&
        allSucceeded(apply(manager, {{IntegrationFeature::ImageAndCbzContextMenu, true}}));
    const QByteArray upgradedScriptContents = readClosed(nautilus);
    ok &= check(repairedPriorScript &&
                upgradedScriptContents.contains("# KetupaView context-menu groups: images folders\n") &&
                upgradedScriptContents.contains(" --context-menu -- \"$selected\"") &&
                !upgradedScriptContents.contains("exit 3"),
                "an owned script without the groups marker upgrades when a group is re-enabled");

    // Nautilus offers the script for everything; the app explains turned-off groups.
    const QString zipSelection = temporary.filePath(QStringLiteral("pages.ZIP"));
    ok &= check(!manager.contextMenuNotice(zipSelection).isEmpty() &&
                manager.contextMenuNotice(temporary.path()).isEmpty() &&
                manager.contextMenuNotice(temporary.filePath(QStringLiteral("a.jpg"))).isEmpty() &&
                manager.contextMenuNotice(temporary.filePath(QStringLiteral("notes.txt"))).isEmpty(),
                "a selection from a turned-off group gets a notice; enabled groups open directly");

    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ZipAnd7zContextMenu, true}})),
                "ZIP/7z/RAR can be enabled without changing image or folder settings");
    QFile archiveMenu(dataHome + QStringLiteral(
        "/kio/servicemenus/ketupaview-zip-7z.desktop"));
    QByteArray archiveMenuContents;
    if (archiveMenu.open(QIODevice::ReadOnly)) {
        archiveMenuContents = archiveMenu.readAll();
        archiveMenu.close();
    }
    ok &= check(archiveMenuContents.contains("application/vnd.rar") &&
                    !archiveMenuContents.contains("application/vnd.comicbook-rar"),
                "general archive service menu includes RAR and excludes CBR");
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzContextMenu, false}})),
                "disabling one group leaves other groups enabled");
    ok &= check(!state(manager, IntegrationFeature::ImageAndCbzContextMenu).enabled &&
                state(manager, IntegrationFeature::ZipAnd7zContextMenu).enabled &&
                state(manager, IntegrationFeature::FolderContextMenu).enabled,
                "independent toggles remain independent after re-rendering the shared script");

    const QString otherExecutable = temporary.filePath(QStringLiteral("Other KetupaView.exe"));
    const bool otherCopied = QFile::copy(QCoreApplication::applicationFilePath(), otherExecutable);
    QFile::setPermissions(otherExecutable, QFile::permissions(otherExecutable) | QFileDevice::ExeOwner);
    IntegrationOptions otherOptions = options;
    otherOptions.executablePath = otherExecutable;
    IntegrationManager otherManager(otherOptions);
    // The context-menu files are one shared set. Another installation sees
    // the entries this one owns, names it, and may take the whole set over.
    const IntegrationState foreignZip = state(otherManager, IntegrationFeature::ZipAnd7zContextMenu);
    ok &= check(otherCopied && foreignZip.status == IntegrationStatus::OtherInstallation &&
                    !foreignZip.enabled && foreignZip.canModify &&
                    foreignZip.explanation.contains(QDir::toNativeSeparators(executable)) &&
                    state(otherManager, IntegrationFeature::FolderContextMenu).status ==
                        IntegrationStatus::OtherInstallation &&
                    state(otherManager, IntegrationFeature::ImageAndCbzContextMenu).status ==
                        IntegrationStatus::Available,
                "another installation's entries are shown as used by it, naming its launcher");
    const auto takeover = apply(otherManager, {
        {IntegrationFeature::ImageAndCbzContextMenu, true}});
    const QByteArray takenOverFoldersBody = readClosed(dolphinFolders);
    const QByteArray takenOverScriptBody = readClosed(nautilus);
    ok &= check(allSucceeded(takeover) &&
                    state(otherManager, IntegrationFeature::ImageAndCbzContextMenu).enabled &&
                    state(otherManager, IntegrationFeature::ZipAnd7zContextMenu).enabled &&
                    state(otherManager, IntegrationFeature::FolderContextMenu).enabled &&
                    takenOverFoldersBody.contains("Other KetupaView.exe") &&
                    takenOverScriptBody.contains("Other KetupaView.exe") &&
                    QDir(dataHome + QStringLiteral("/nautilus/scripts")).entryList(QDir::Files).size() == 1,
                "enabling an entry takes over the whole set and keeps the enabled entries");
    ok &= check(state(manager, IntegrationFeature::FolderContextMenu).status ==
                    IntegrationStatus::OtherInstallation &&
                    state(manager, IntegrationFeature::FolderContextMenu)
                        .explanation.contains(QDir::toNativeSeparators(otherExecutable)),
                "the previous owner then sees the entries as used by the other installation");
    // Hand back (switching images off on the way): the original state returns.
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzContextMenu, false}})) &&
                    !QFileInfo::exists(dolphinImages) &&
                    !state(manager, IntegrationFeature::ImageAndCbzContextMenu).enabled &&
                    state(manager, IntegrationFeature::ZipAnd7zContextMenu).status ==
                        IntegrationStatus::Enabled &&
                    state(manager, IntegrationFeature::FolderContextMenu).status ==
                        IntegrationStatus::Enabled,
                "the set can be handed back, with an entry switched off in the same save");

    // An installation whose launcher is gone (a deleted or moved AppImage)
    // needs repair; enabling an entry here replaces its files.
    const QString goneExecutable = temporary.filePath(QStringLiteral("Gone KetupaView.exe"));
    const bool goneCopied = QFile::copy(QCoreApplication::applicationFilePath(), goneExecutable);
    QFile::setPermissions(goneExecutable, QFile::permissions(goneExecutable) | QFileDevice::ExeOwner);
    IntegrationOptions goneOptions = options;
    goneOptions.executablePath = goneExecutable;
    IntegrationManager goneManager(goneOptions);
    const bool goneTookOver = goneCopied && allSucceeded(apply(goneManager, {
        {IntegrationFeature::ZipAnd7zContextMenu, true}}));
    QFile::remove(goneExecutable);
    const IntegrationState staleFolders = state(manager, IntegrationFeature::FolderContextMenu);
    ok &= check(goneTookOver && staleFolders.status == IntegrationStatus::NeedsRepair &&
                    staleFolders.canModify &&
                    staleFolders.explanation.contains(QDir::toNativeSeparators(goneExecutable)),
                "entries of a launcher that no longer exists need repair");
    ok &= check(allSucceeded(apply(manager, {{IntegrationFeature::FolderContextMenu, true}})) &&
                    state(manager, IntegrationFeature::ZipAnd7zContextMenu).status ==
                        IntegrationStatus::Enabled &&
                    state(manager, IntegrationFeature::FolderContextMenu).status ==
                        IntegrationStatus::Enabled,
                "repair moves the stale entries back to this installation");

    // Both command formats name the launcher, including awkward paths.
    using ketupaview::platform::linux_detail::contextMenuLauncher;
    using ketupaview::platform::linux_detail::shellQuote;
    const QString awkward = QStringLiteral("/tmp/Ketupa View & ' $ \\ \" 50%.AppImage");
    ok &= check(contextMenuLauncher(("Exec=" + execLineArgument(awkward) + " -- %F\n").toUtf8()).path ==
                        awkward &&
                    contextMenuLauncher(("exec " + shellQuote(awkward) + " -- \"$selected\"\n")
                                            .toUtf8()).path == awkward &&
                    contextMenuLauncher(("exec " + shellQuote(awkward) +
                                         " --context-menu -- \"$selected\"\n").toUtf8()).path == awkward &&
                    contextMenuLauncher("exec flatpak run --file-forwarding com.ketupaview.KetupaView -- @@ \"$selected\" @@\n")
                        .flatpak &&
                    contextMenuLauncher("exec flatpak run --file-forwarding com.ketupaview.KetupaView --context-menu -- @@ \"$selected\" @@\n")
                        .flatpak,
                "the launcher is read back from Dolphin and Nautilus command lines");

    ok &= check(manager.desktopFileId() == QStringLiteral("ketupaview"),
                "an unregistered AppImage reports its embedded ketupaview desktop entry");
    {
        IntegrationOptions nativeOptions = options;
        nativeOptions.appImage = false;
        ok &= check(IntegrationManager(nativeOptions).desktopFileId() == QStringLiteral("ketupaview"),
                    "a native installation reports ketupaview.desktop");
    }
    const auto associationOn = apply(manager, {
        {IntegrationFeature::ImageAndCbzAssociation, true}});
    ok &= check(allSucceeded(associationOn), "optional image/CBZ Open With entry registers");
    const QString applications = dataHome + QStringLiteral("/applications");
    const QStringList registered = QDir(applications).entryList(
        {QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
    const QString registeredDesktopPath = registered.size() == 1
        ? applications + QLatin1Char('/') + registered.front() : QString();
    QByteArray registeredContents;
    bool noArchiveAssociation = registered.size() == 1;
    if (noArchiveAssociation) {
        QFile desktop(registeredDesktopPath);
        noArchiveAssociation = desktop.open(QIODevice::ReadOnly);
        if (noArchiveAssociation) {
            registeredContents = desktop.readAll();
            noArchiveAssociation = registeredContents.contains("\" -- %F\n") &&
                registeredContents.contains("application/vnd.comicbook+zip") &&
                registeredContents.contains("application/vnd.comicbook-rar") &&
                !registeredContents.contains("application/zip") &&
                !registeredContents.contains("application/x-7z-compressed") &&
                !registeredContents.contains("application/vnd.rar") &&
                !registeredContents.contains("inode/directory");
        }
    }
    ok &= check(!registeredDesktopPath.isEmpty() &&
                    manager.desktopFileId() == QFileInfo(registeredDesktopPath).completeBaseName(),
                "a registered AppImage reports its own Open With entry as the Wayland app ID");
    ok &= check(noArchiveAssociation,
                "Open With registration advertises images, CBZ and CBR only and never changes defaults");
    ok &= check(registeredContents.count("StartupWMClass=KetupaView\n") == 1 &&
                !registeredContents.contains("StartupWMClass=ketupaview"),
                "Open With desktop entry matches Qt/XCB WM_CLASS used by Plasma");
    const QString registeredIconName = !registeredDesktopPath.isEmpty()
        ? QFileInfo(registeredDesktopPath).completeBaseName() : QString();
    const bool registeredIconResolvable = !registeredIconName.isEmpty() &&
        registeredContents.contains((QStringLiteral("Icon=") + registeredIconName +
                                     QLatin1Char('\n')).toUtf8()) &&
        allIconSizesMatch(dataHome, registeredIconName);
    ok &= check(registeredIconResolvable,
                "Open With desktop icon name resolves to the installed KetupaView image");
    if (registered.size() == 1) {
        ok &= check(validateDesktopFile(applications + QLatin1Char('/') + registered.front()),
                    "generated Open With desktop entry validates when the validator is installed");
    }
    ok &= check(state(manager, IntegrationFeature::ImageAndCbzAssociation).status ==
                    IntegrationStatus::Enabled,
                "association state is inspected from the owned desktop file");
    // Simulate a valid, owned Open With entry written by an older KetupaView.
    // Re-enabling must update its WM_CLASS in place without changing its ID.
    bool legacyClassUpgraded = false;
    const qsizetype headerEnd = registeredContents.indexOf('\n');
    if (!registeredDesktopPath.isEmpty() && headerEnd >= 0) {
        const QByteArray oldMarker = registeredContents.left(headerEnd);
        const qsizetype ownerStart = oldMarker.indexOf(" owner=");
        QByteArray legacyBody = registeredContents.mid(headerEnd + 1);
        if (ownerStart >= 0 &&
            legacyBody.count("StartupWMClass=KetupaView\n") == 1) {
            legacyBody.replace("StartupWMClass=KetupaView\n", "");
            // Test the previously shipped full-resolution 512x512 icon and
            // the hand-copied 256x256 Plasma workaround in the same upgrade.
            QFile legacyResource(QStringLiteral(":/icons/ketupaview.png"));
            bool legacyIconsStaged = legacyResource.open(QIODevice::ReadOnly);
            if (legacyIconsStaged) {
                const QByteArray legacyPng = legacyResource.readAll();
                for (const int size : {256, 512}) {
                    QFile legacyIcon(themedIconPath(dataHome, registeredIconName, size));
                    if (!legacyIcon.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
                        legacyIcon.write(legacyPng) != legacyPng.size()) {
                        legacyIconsStaged = false;
                    }
                }
            }
            const QByteArray owner = oldMarker.mid(ownerStart + 7);
            const QByteArray legacyContents =
                "# KetupaView-OS-Integration v1 sha256=" +
                QCryptographicHash::hash(legacyBody, QCryptographicHash::Sha256).toHex() +
                " owner=" + owner + '\n' + legacyBody;
            QFile legacyDesktop(registeredDesktopPath);
            if (legacyDesktop.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                const bool legacyWritten = legacyDesktop.write(legacyContents) ==
                                           legacyContents.size();
                legacyDesktop.close();
                if (legacyWritten && allSucceeded(apply(manager, {
                        {IntegrationFeature::ImageAndCbzAssociation, true}}))) {
                    QFile updatedDesktop(registeredDesktopPath);
                    if (updatedDesktop.open(QIODevice::ReadOnly)) {
                        const QByteArray updatedContents = updatedDesktop.readAll();
                        const QStringList updatedEntries = QDir(applications).entryList(
                            {QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
                        legacyClassUpgraded =
                            updatedEntries == registered &&
                            updatedContents.count("StartupWMClass=KetupaView\n") == 1 &&
                            registeredIconResolvable && legacyIconsStaged &&
                            allIconSizesMatch(dataHome, registeredIconName) &&
                            state(manager, IntegrationFeature::ImageAndCbzAssociation).status ==
                                IntegrationStatus::Enabled;
                    }
                }
            }
        }
    }
    ok &= check(legacyClassUpgraded,
                "re-enabling an owned legacy Open With entry upgrades WM_CLASS and sized icons in place");
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                QDir(applications).entryList({QStringLiteral("ketupaview-user-*.desktop")},
                                             QDir::Files).isEmpty() &&
                noIconSizesRemain(dataHome, registeredIconName),
                "removal deletes the owned Open With entry and all 11 icon sizes");
    ok &= check(manager.desktopFileId() == QStringLiteral("ketupaview"),
                "removing the Open With entry returns the app ID to ketupaview");

    // AppImage managers (Gear Lever, AppImageLauncher, appimaged) copy the
    // embedded entry under their own name; it is found by what it runs.
    {
        using ketupaview::platform::linux_detail::desktopExecProgram;
        ok &= check(desktopExecProgram(QStringLiteral("env APPIMAGELAUNCHER_DISABLE=1 \"/a b/K \\\"V\\\".AppImage\" %F")) ==
                            QStringLiteral("/a b/K \"V\".AppImage") &&
                        desktopExecProgram(QStringLiteral("/opt/x.AppImage --no-sandbox %U")) ==
                            QStringLiteral("/opt/x.AppImage") &&
                        desktopExecProgram(QStringLiteral("\"/opt/50%% off.AppImage\" %F")) ==
                            QStringLiteral("/opt/50% off.AppImage") &&
                        desktopExecProgram(QString()).isEmpty(),
                    "the program of an Exec line is found after env and its assignments");
        const QString toolEntry = applications + QStringLiteral("/gearlever_ketupaview_ab12cd.desktop");
        const QString hiddenEntry = applications + QStringLiteral("/appimagekit_hidden-KetupaView.desktop");
        const QString otherProgramEntry = applications + QStringLiteral("/other.desktop");
        const auto writeEntry = [](const QString &path, const QByteArray &body) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                   file.write(body) == body.size();
        };
        const QByteArray execLine = ("Exec=env DESKTOPINTEGRATION=1 " + execLineArgument(executable) + " %F\n").toUtf8();
        const bool entriesWritten =
            writeEntry(hiddenEntry, "[Desktop Entry]\nType=Application\nName=KetupaView\n" + execLine + "Hidden=true\n") &&
            writeEntry(otherProgramEntry, "[Desktop Entry]\nType=Application\nName=Other\nExec=/usr/bin/true %F\n") &&
            writeEntry(toolEntry, "[Desktop Entry]\nType=Application\nName=KetupaView\n" + execLine +
                                      "Icon=gearlever_ketupaview_ab12cd\n[Desktop Action New]\nExec=/usr/bin/true\n");
        const IntegrationState toolState = state(manager, IntegrationFeature::ImageAndCbzAssociation);
        ok &= check(entriesWritten && toolState.status == IntegrationStatus::OtherTool &&
                        toolState.enabled && !toolState.canModify &&
                        toolState.explanation.contains(QStringLiteral("gearlever_ketupaview_ab12cd.desktop")),
                    "an AppImage manager's entry for this AppImage is reported instead of offering a second one");
        ok &= check(manager.desktopFileId() == QStringLiteral("gearlever_ketupaview_ab12cd"),
                    "the Wayland app ID follows the AppImage manager's entry");
        ok &= check(!allSucceeded(apply(manager, {{IntegrationFeature::ImageAndCbzAssociation, true}})) &&
                        QDir(applications).entryList({QStringLiteral("ketupaview-user-*.desktop")},
                                                     QDir::Files).isEmpty(),
                    "KetupaView does not add a second menu entry next to the manager's");
        IntegrationOptions otherCopyOptions = options;
        otherCopyOptions.executablePath = QCoreApplication::applicationFilePath();
        ok &= check(state(IntegrationManager(otherCopyOptions), IntegrationFeature::ImageAndCbzAssociation)
                            .status != IntegrationStatus::OtherTool,
                    "an entry for a different AppImage path is not this copy's");
        // An entry of ours that predates the manager's stays removable.
        ok &= check(QFile::remove(toolEntry) &&
                        allSucceeded(apply(manager, {{IntegrationFeature::ImageAndCbzAssociation, true}})) &&
                        writeEntry(toolEntry, "[Desktop Entry]\nType=Application\nName=KetupaView\n" + execLine),
                    "own entry registered before the manager's entry appears");
        const IntegrationState bothState = state(manager, IntegrationFeature::ImageAndCbzAssociation);
        ok &= check(bothState.status == IntegrationStatus::Enabled && bothState.canModify &&
                        bothState.explanation.contains(QStringLiteral("gearlever_ketupaview_ab12cd.desktop")) &&
                        manager.desktopFileId().startsWith(QStringLiteral("ketupaview-user-")),
                    "with both entries, KetupaView's own stays enabled, can be turned off and names the other");
        ok &= check(allSucceeded(apply(manager, {{IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                        QFile::remove(toolEntry) && QFile::remove(hiddenEntry) &&
                        QFile::remove(otherProgramEntry) &&
                        state(manager, IntegrationFeature::ImageAndCbzAssociation).status ==
                            IntegrationStatus::Available &&
                        manager.desktopFileId() == QStringLiteral("ketupaview"),
                    "without the manager's entry the opt-in is offered again");
    }

    // A second AppImage that still exists is a live registration, not a stale
    // one: enabling this copy must leave the other copy's entry in place.
    const QString otherAppImage =
        temporary.filePath(QStringLiteral("KetupaView other AppImage.exe"));
    const bool otherImageCopied = QFile::copy(executable, otherAppImage);
    QFile::setPermissions(otherAppImage,
                          QFile::permissions(otherAppImage) | QFileDevice::ExeOwner);
    IntegrationOptions secondOptions = options;
    secondOptions.executablePath = otherAppImage;
    IntegrationManager secondManager(secondOptions);
    const bool otherAssociationAdded = otherImageCopied && allSucceeded(apply(secondManager, {
        {IntegrationFeature::ImageAndCbzAssociation, true}}));
    const bool currentAssociationAdded = allSucceeded(apply(manager, {
        {IntegrationFeature::ImageAndCbzAssociation, true}}));
    const QStringList coexistingEntries = QDir(applications).entryList(
        {QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
    ok &= check(otherAssociationAdded && currentAssociationAdded &&
                    coexistingEntries.size() == 2 &&
                    state(secondManager, IntegrationFeature::ImageAndCbzAssociation).status ==
                        IntegrationStatus::Enabled,
                "enabling one AppImage keeps another existing AppImage's registration");
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                    allSucceeded(apply(secondManager, {
                        {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                    QDir(applications).entryList({QStringLiteral("ketupaview-user-*.desktop")},
                                                 QDir::Files).isEmpty(),
                "coexisting AppImage registrations remain independently removable");
    QFile::remove(otherAppImage);

    const QString oldAppImage = temporary.filePath(QStringLiteral("KetupaView old AppImage.exe"));
    const bool oldImageCopied = QFile::copy(executable, oldAppImage);
    QFile::setPermissions(oldAppImage, QFile::permissions(oldAppImage) | QFileDevice::ExeOwner);
    IntegrationOptions oldOptions = options;
    oldOptions.executablePath = oldAppImage;
    IntegrationManager oldManager(oldOptions);
    const bool oldAssociationAdded = oldImageCopied && allSucceeded(apply(oldManager, {
        {IntegrationFeature::ImageAndCbzAssociation, true}}));
    const QStringList oldDesktopNames = QDir(applications).entryList(
        {QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
    const bool oldDesktopFound = oldDesktopNames.size() == 1;
    if (oldDesktopFound) {
        QFile::remove(oldAppImage);
    }
    ok &= check(oldAssociationAdded && oldDesktopFound &&
                state(manager, IntegrationFeature::ImageAndCbzAssociation).status ==
                    IntegrationStatus::NeedsRepair,
                "a moved AppImage registration is detected from its owned launcher metadata");
    const bool repaired = allSucceeded(apply(manager, {
        {IntegrationFeature::ImageAndCbzAssociation, true}}));
    const QStringList repairedDesktopNames = QDir(applications).entryList(
        {QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
    const QString oldIconName = oldDesktopFound
        ? QFileInfo(oldDesktopNames.front()).completeBaseName() : QString();
    const QString repairedIconName = repairedDesktopNames.size() == 1
        ? QFileInfo(repairedDesktopNames.front()).completeBaseName() : QString();
    ok &= check(repaired && repairedDesktopNames.size() == 1 &&
                repairedDesktopNames.front() != oldDesktopNames.value(0) &&
                noIconSizesRemain(dataHome, oldIconName) &&
                allIconSizesMatch(dataHome, repairedIconName),
                "repair removes every stale AppImage icon size and installs the replacement variants");
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                noIconSizesRemain(dataHome, repairedIconName),
                "repaired AppImage association and all icon variants remain removable");

    QFile appendScript(nautilus);
    if (appendScript.open(QIODevice::Append | QIODevice::Text)) {
        appendScript.write("# user modification\n");
        appendScript.close();
    } else {
        ok &= check(false, "could not prepare modified-script ownership fixture");
    }
    const auto conflict = apply(manager, {{IntegrationFeature::FolderContextMenu, false}});
    QFile preservedScript(nautilus);
    ok &= check(!allSucceeded(conflict) && preservedScript.open(QIODevice::ReadOnly) &&
                preservedScript.readAll().contains("# user modification"),
                "edited user script is not overwritten or removed");

    IntegrationOptions iconLifecycleOptions = options;
    iconLifecycleOptions.dataHome = temporary.filePath(QStringLiteral("icon-lifecycle data"));
    IntegrationManager iconLifecycleManager(iconLifecycleOptions);
    const bool iconEnable = allSucceeded(apply(iconLifecycleManager, {
        {IntegrationFeature::FolderContextMenu, true}}));
    const QString iconLifecycleDirectory = iconLifecycleOptions.dataHome +
        QStringLiteral("/icons/hicolor/512x512/apps");
    const QStringList lifecycleIcons = QDir(iconLifecycleDirectory)
        .entryList({QStringLiteral("ketupaview-menu-*.png")}, QDir::Files);
    const QString lifecycleName = lifecycleIcons.size() == 1
        ? QFileInfo(lifecycleIcons.front()).completeBaseName() : QString();
    const bool iconPresent = !lifecycleName.isEmpty() &&
        allIconSizesMatch(iconLifecycleOptions.dataHome, lifecycleName);

    ok &= check(iconEnable && iconPresent,
                "enabling a context action installs all 11 hicolor icon sizes");

    // An AppImage with older artwork wrote different bytes under the same
    // owner-hashed name. Our owned service menu proves they are ours, so
    // saving refreshes them and removal deletes them (regression: both used
    // to fail with "A different icon already uses this integration name").
    const QByteArray olderArtwork("older KetupaView artwork");
    const bool olderStaged = !lifecycleName.isEmpty() &&
        stageIcons(iconLifecycleOptions.dataHome, lifecycleName, olderArtwork);
    ok &= check(olderStaged && allSucceeded(apply(iconLifecycleManager, {
                    {IntegrationFeature::ImageAndCbzContextMenu, true}})) &&
                    allIconSizesMatch(iconLifecycleOptions.dataHome, lifecycleName),
                "saving with an owned menu replaces context icons from older artwork");
    const bool olderRestaged = olderStaged &&
        stageIcons(iconLifecycleOptions.dataHome, lifecycleName, olderArtwork);
    const bool iconDisable = olderRestaged && allSucceeded(apply(iconLifecycleManager, {
        {IntegrationFeature::ImageAndCbzContextMenu, false},
        {IntegrationFeature::FolderContextMenu, false}}));
    ok &= check(iconDisable &&
                noIconSizesRemain(iconLifecycleOptions.dataHome, lifecycleName),
                "removing the final context action deletes all 11 icon sizes, even older artwork");

    // With no owned menu or script left, nothing vouches for an icon of that
    // name: an unknown one must block enabling and stay untouched.
    const QByteArray foreignIcon("icon from another program");
    const bool foreignStaged = !lifecycleName.isEmpty() &&
        stageIcons(iconLifecycleOptions.dataHome, lifecycleName, foreignIcon);
    ok &= check(foreignStaged && !allSucceeded(apply(iconLifecycleManager, {
                    {IntegrationFeature::FolderContextMenu, true}})) &&
                    iconSizesHoldBytes(iconLifecycleOptions.dataHome, lifecycleName, foreignIcon) &&
                    !QFileInfo::exists(iconLifecycleOptions.dataHome +
                        QStringLiteral("/kio/servicemenus/ketupaview-folders.desktop")),
                "an unknown icon without an owned entry blocks enabling and is never replaced");

    // The same regression for the Open With entry and its icons.
    IntegrationOptions openWithOptions = options;
    openWithOptions.dataHome = temporary.filePath(QStringLiteral("open-with older artwork"));
    IntegrationManager openWithManager(openWithOptions);
    const bool openWithEnabled = allSucceeded(apply(openWithManager, {
        {IntegrationFeature::ImageAndCbzAssociation, true}}));
    const QStringList openWithEntries =
        QDir(openWithOptions.dataHome + QStringLiteral("/applications"))
            .entryList({QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
    const QString openWithIcon = openWithEntries.size() == 1
        ? QFileInfo(openWithEntries.front()).completeBaseName() : QString();
    const bool openWithStaged = openWithEnabled && !openWithIcon.isEmpty() &&
        stageIcons(openWithOptions.dataHome, openWithIcon, olderArtwork);
    ok &= check(openWithStaged && allSucceeded(apply(openWithManager, {
                    {IntegrationFeature::ImageAndCbzAssociation, true}})) &&
                    allIconSizesMatch(openWithOptions.dataHome, openWithIcon),
                "saving an owned Open With entry replaces icons from older artwork");
    const bool openWithRestaged = openWithStaged &&
        stageIcons(openWithOptions.dataHome, openWithIcon, olderArtwork);
    ok &= check(openWithRestaged && allSucceeded(apply(openWithManager, {
                    {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                    QDir(openWithOptions.dataHome + QStringLiteral("/applications"))
                        .entryList({QStringLiteral("ketupaview-user-*.desktop")},
                                   QDir::Files).isEmpty() &&
                    noIconSizesRemain(openWithOptions.dataHome, openWithIcon),
                "removing an owned Open With entry deletes icons from older artwork");

#ifdef Q_OS_WIN
    const QString registryFile = temporary.filePath(QStringLiteral("registry-adapter.ini"));
    IntegrationOptions windowsOptions;
    windowsOptions.executablePath = executable;
    windowsOptions.registryTestFile = registryFile;
    IntegrationManager windowsManager(windowsOptions);
    ok &= check(state(windowsManager, IntegrationFeature::ImageAndCbzAssociation).status ==
                    IntegrationStatus::Available,
                "Windows registry adapter starts with no handler registration");
    const QVector<IntegrationRequest> windowsEnable{
        {IntegrationFeature::ImageAndCbzAssociation, true},
        {IntegrationFeature::ImageAndCbzContextMenu, true},
        {IntegrationFeature::ZipAnd7zContextMenu, true},
        {IntegrationFeature::FolderContextMenu, true}};
    ok &= check(allSucceeded(windowsManager.apply(windowsEnable)),
                "Windows handler and all three verbs register through the isolated registry adapter");
    QSettings registry(registryFile, QSettings::IniFormat);
    QStringList registeredApplications;
    registry.beginGroup(QStringLiteral("Software/RegisteredApplications"));
    registeredApplications = registry.childKeys();
    registry.endGroup();
    const QStringList allRegistryKeys = registry.allKeys();
    QStringList contextVerbCommands;
    for (const QString &key : allRegistryKeys) {
        if ((key.contains(QStringLiteral("SystemFileAssociations/")) ||
             key.contains(QStringLiteral("Software/Classes/Directory/shell/"))) &&
            key.endsWith(QStringLiteral("/command/__default_value__"))) {
            contextVerbCommands.append(registry.value(key).toString());
        }
    }
    const bool firstItemOnlyCommands = !contextVerbCommands.isEmpty() &&
        std::all_of(contextVerbCommands.cbegin(), contextVerbCommands.cend(), [](const QString &command) {
            return command.endsWith(QStringLiteral(" -- \"%1\"")) &&
                   !command.contains(QStringLiteral("%*"));
        });
    ok &= check(firstItemOnlyCommands,
                "Windows Player verbs launch one process with the first selected path only");
    const bool noDefaults = !registry.contains(QStringLiteral("Software/Classes/.jpg/__default_value__")) &&
                            !registry.contains(QStringLiteral("Software/Classes/.zip/__default_value__")) &&
                            !registry.contains(QStringLiteral("Software/Classes/.rar/__default_value__")) &&
                            !registry.contains(QStringLiteral("Software/Classes/.cbr/__default_value__")) &&
                            !registry.contains(QStringLiteral("Software/Classes/.heic/__default_value__")) &&
                            !registry.contains(QStringLiteral("Software/Classes/.heif/__default_value__")) &&
                            std::none_of(allRegistryKeys.cbegin(), allRegistryKeys.cend(),
                                [](const QString &key) { return key.contains(QStringLiteral("UserChoice")); });
    ok &= check(registeredApplications.size() == 1 && noDefaults,
                "Windows registration adds Open With capabilities without extension defaults/UserChoice");
    ok &= check(state(windowsManager, IntegrationFeature::ImageAndCbzAssociation).status ==
                    IntegrationStatus::Enabled &&
                state(windowsManager, IntegrationFeature::FolderContextMenu).enabled,
                "Windows registry inspection reads the current registered feature state");

    const QString cbrOpenWithPrefix = QStringLiteral("Software/Classes/.cbr/OpenWithProgids/");
    const bool registeredCbrOpenWith = std::any_of(
        allRegistryKeys.cbegin(), allRegistryKeys.cend(), [&cbrOpenWithPrefix](const QString &key) {
            return key.startsWith(cbrOpenWithPrefix);
        });
    const QStringList heifExtensions{
        QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("hif")};
    const bool registeredHeifOpenWith = std::all_of(
        heifExtensions.cbegin(), heifExtensions.cend(), [&](const QString &extension) {
            const QString prefix = QStringLiteral("Software/Classes/.%1/OpenWithProgids/")
                .arg(extension);
            return std::any_of(allRegistryKeys.cbegin(), allRegistryKeys.cend(),
                               [&prefix](const QString &key) {
                                   return key.startsWith(prefix);
                               });
        });
    ok &= check(registeredHeifOpenWith,
                "Windows registers HEIC, HEIF and HIF Open With without default handlers");
    const bool noRarOpenWith = std::none_of(
        allRegistryKeys.cbegin(), allRegistryKeys.cend(), [](const QString &key) {
            return key.startsWith(QStringLiteral("Software/Classes/.rar/OpenWithProgids/"));
        });
    const bool cbrContext = std::any_of(
        allRegistryKeys.cbegin(), allRegistryKeys.cend(), [](const QString &key) {
            return key.startsWith(QStringLiteral(
                "Software/Classes/SystemFileAssociations/.cbr/shell/"));
        });
    const bool rarContext = std::any_of(
        allRegistryKeys.cbegin(), allRegistryKeys.cend(), [](const QString &key) {
            return key.startsWith(QStringLiteral(
                "Software/Classes/SystemFileAssociations/.rar/shell/"));
        });
    ok &= check(registeredCbrOpenWith && noRarOpenWith && cbrContext && rarContext,
                "Windows offers CBR Open With and keeps RAR context-menu-only");

    // Model an older install that predates CBR/RAR, then verify re-enabling
    // each owned group fills the newly added extension entries.
    const QString registeredName = registeredApplications.value(0);
    const QString registrationId = registeredName.mid(
        QStringLiteral("KetupaView.Portable.").size());
    const QString capabilitiesPath = QStringLiteral("Software/KetupaView/Capabilities/") +
                                     registrationId;
    registry.remove(capabilitiesPath + QStringLiteral("/FileAssociations/.cbr"));
    registry.remove(QStringLiteral("Software/Classes/.cbr/OpenWithProgids"));
    registry.remove(QStringLiteral("Software/Classes/SystemFileAssociations/.cbr/shell"));
    registry.remove(QStringLiteral("Software/Classes/SystemFileAssociations/.rar/shell"));
    registry.sync();
    const bool upgradedOldRegistration = allSucceeded(apply(windowsManager, {
                    {IntegrationFeature::ImageAndCbzAssociation, true},
                    {IntegrationFeature::ImageAndCbzContextMenu, true},
                    {IntegrationFeature::ZipAnd7zContextMenu, true}}));
    const QStringList upgradedRegistryKeys = registry.allKeys();
    ok &= check(upgradedOldRegistration &&
                    std::any_of(upgradedRegistryKeys.cbegin(), upgradedRegistryKeys.cend(),
                        [&cbrOpenWithPrefix](const QString &key) {
                            return key.startsWith(cbrOpenWithPrefix);
                        }) &&
                    std::any_of(upgradedRegistryKeys.cbegin(), upgradedRegistryKeys.cend(),
                        [](const QString &key) {
                            return key.startsWith(QStringLiteral(
                                "Software/Classes/SystemFileAssociations/.rar/shell/"));
                        }) &&
                    std::any_of(upgradedRegistryKeys.cbegin(), upgradedRegistryKeys.cend(),
                        [](const QString &key) {
                            return key.startsWith(QStringLiteral(
                                "Software/Classes/SystemFileAssociations/.cbr/shell/"));
                        }),
                "re-enabling older Windows registrations upgrades CBR Open With and RAR/CBR verbs");
    QVector<IntegrationRequest> windowsDisable;
    for (IntegrationFeature feature : {IntegrationFeature::ImageAndCbzAssociation,
                                       IntegrationFeature::ImageAndCbzContextMenu,
                                       IntegrationFeature::ZipAnd7zContextMenu,
                                       IntegrationFeature::FolderContextMenu}) {
        windowsDisable.append({feature, false});
    }
    const auto windowsRemoval = windowsManager.apply(windowsDisable);
    const QStringList keysAfterWindowsRemoval = registry.allKeys();
    ok &= check(allSucceeded(windowsRemoval) &&
                std::none_of(keysAfterWindowsRemoval.cbegin(), keysAfterWindowsRemoval.cend(),
                    [](const QString &key) { return key.contains(QStringLiteral("OpenWithProgids")); }),
                "Windows removal uses the test adapter and does not target the live registry");

    const QString movedRegistry = temporary.filePath(QStringLiteral("moved-registry.ini"));
    const QString previousExecutable = temporary.filePath(QStringLiteral("Old KetupaView.exe"));
    const bool copiedPrevious = QFile::copy(executable, previousExecutable);
    QFile::setPermissions(previousExecutable, QFile::permissions(previousExecutable) | QFileDevice::ExeOwner);
    IntegrationOptions previousOptions = windowsOptions;
    previousOptions.registryTestFile = movedRegistry;
    previousOptions.executablePath = previousExecutable;
    IntegrationManager previousManager(previousOptions);
    const bool previousRegistered = copiedPrevious && allSucceeded(apply(previousManager, {
        {IntegrationFeature::ImageAndCbzAssociation, true},
        {IntegrationFeature::ImageAndCbzContextMenu, true}}));
    const bool previousRemoved = QFile::remove(previousExecutable);
    IntegrationOptions repairedOptions = windowsOptions;
    repairedOptions.registryTestFile = movedRegistry;
    IntegrationManager repairedWindowsManager(repairedOptions);
    const IntegrationState staleHandler =
        state(repairedWindowsManager, IntegrationFeature::ImageAndCbzAssociation);
    const IntegrationState staleVerb =
        state(repairedWindowsManager, IntegrationFeature::ImageAndCbzContextMenu);
    if (!previousRegistered || !previousRemoved || staleHandler.status != IntegrationStatus::NeedsRepair ||
        staleVerb.status != IntegrationStatus::NeedsRepair) {
        QTextStream(stderr) << "Windows moved registration diagnostics: registered=" << previousRegistered
                            << " removed=" << previousRemoved
                            << " association=" << IntegrationManager::statusName(staleHandler.status)
                            << " context=" << IntegrationManager::statusName(staleVerb.status) << Qt::endl;
        QSettings movedStore(movedRegistry, QSettings::IniFormat);
        for (const QString &key : movedStore.allKeys()) {
            if (key.contains(QStringLiteral("SystemFileAssociations/.jpg/shell")) &&
                key.endsWith(QStringLiteral("/KetupaViewOwner"))) {
                const QString owner = movedStore.value(key).toString();
                QTextStream(stderr) << "context-owner=" << owner
                                    << " exists=" << QFileInfo::exists(owner) << Qt::endl;
            }
        }
    }
    ok &= check(previousRegistered && staleHandler.status == IntegrationStatus::NeedsRepair,
                "Windows backend detects a stale image-handler registration after the executable moves");
    ok &= check(staleVerb.status == IntegrationStatus::NeedsRepair,
                "Windows backend detects stale per-user records after the executable moves");
    ok &= check(allSucceeded(apply(repairedWindowsManager, {
                    {IntegrationFeature::ImageAndCbzAssociation, true},
                    {IntegrationFeature::ImageAndCbzContextMenu, true}})) &&
                state(repairedWindowsManager, IntegrationFeature::ImageAndCbzAssociation).status ==
                    IntegrationStatus::Enabled,
                "explicitly re-enabling Windows features repairs stale registrations only");
#endif

    // Flatpak UI integration: no host executable helper is needed. The
    // Preferences page edits only explicitly chosen user-owned menu files
    // under the sandbox's narrow host XDG data mounts.
    {
        IntegrationOptions flatpakOptions;
        flatpakOptions.dataHome = temporary.filePath(QStringLiteral("flatpak-host-data"));
        flatpakOptions.executablePath = executable;
        flatpakOptions.forceFilesystemBackend = true;
        flatpakOptions.flatpak = true;
        IntegrationManager flatpakManager(flatpakOptions);
        ok &= check(flatpakManager.desktopFileId() == QStringLiteral("com.ketupaview.KetupaView"),
                    "the Flatpak reports its application ID as the Wayland app ID");
        const IntegrationState association = state(
            flatpakManager, IntegrationFeature::ImageAndCbzAssociation);
        ok &= check(association.status == IntegrationStatus::PackageManaged &&
                        association.enabled && !association.canModify,
                    "Flatpak Open With registration is package-managed and not editable");
        bool flatpakInitial = true;
        for (const IntegrationFeature feature : {
                 IntegrationFeature::ImageAndCbzContextMenu,
                 IntegrationFeature::ZipAnd7zContextMenu,
                 IntegrationFeature::FolderContextMenu}) {
            const IntegrationState item = state(flatpakManager, feature);
            flatpakInitial &= item.status == IntegrationStatus::Available &&
                              item.canModify && !item.enabled;
        }
        ok &= check(flatpakInitial,
                    "Flatpak Preferences expose three independently editable menu groups");
        const auto enable = flatpakManager.apply({
            {IntegrationFeature::ImageAndCbzContextMenu, true},
            {IntegrationFeature::FolderContextMenu, true}});
        ok &= check(allSucceeded(enable), "Flatpak context actions install only on user request");
        const QString folderPath = flatpakOptions.dataHome +
            QStringLiteral("/kio/servicemenus/ketupaview-folders.desktop");
        const QString imagesPath = flatpakOptions.dataHome +
            QStringLiteral("/kio/servicemenus/ketupaview-images-cbz.desktop");
        const QString scriptPath = flatpakOptions.dataHome +
            QStringLiteral("/nautilus/scripts/View with KetupaView");
        QByteArray dolphinBody;
        QByteArray nautilusBody;
        {
            // Closed before the entries are removed below: Windows refuses
            // to delete a file that is still open.
            QFile dolphin(folderPath);
            QFile nautilus(scriptPath);
            if (dolphin.open(QIODevice::ReadOnly)) dolphinBody = dolphin.readAll();
            if (nautilus.open(QIODevice::ReadOnly)) nautilusBody = nautilus.readAll();
        }
        ok &= check(dolphinBody.contains("flatpak run --file-forwarding") &&
                        dolphinBody.contains("com.ketupaview.KetupaView") &&
                        dolphinBody.contains("@@ %F @@") &&
                        dolphinBody.contains("Icon=com.ketupaview.KetupaView") &&
                        nautilusBody.contains("flatpak run --file-forwarding") &&
                        nautilusBody.contains("@@ \"$selected\" @@"),
                    "Flatpak Dolphin and Nautilus actions launch host Flatpak with safe file forwarding");
        ok &= check(QFileInfo::exists(imagesPath) &&
                        !QFileInfo::exists(flatpakOptions.dataHome +
                            QStringLiteral("/icons/hicolor/16x16/apps/ketupaview-menu-")),
                    "Flatpak menu actions reuse its exported icon, not unmanaged host icons");
        ok &= check(!allSucceeded(flatpakManager.apply({
                        {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                        state(flatpakManager, IntegrationFeature::ImageAndCbzAssociation).enabled,
                    "Flatpak user changes cannot override package-managed MIME registration");
        const auto disable = flatpakManager.apply({
            {IntegrationFeature::ImageAndCbzContextMenu, false},
            {IntegrationFeature::FolderContextMenu, false}});
        ok &= check(allSucceeded(disable) && !QFileInfo::exists(folderPath) &&
                        !QFileInfo::exists(imagesPath) &&
                        !QFileInfo::exists(scriptPath),
                    "Flatpak Preferences can remove only its owned host menu entries");
        QFile userModified(folderPath);
        if (flatpakManager.apply({{IntegrationFeature::FolderContextMenu, true}}).first().success &&
            userModified.open(QIODevice::Append)) {
            userModified.write("# user edit\n");
            userModified.close();
        }
        ok &= check(!flatpakManager.apply({
                        {IntegrationFeature::FolderContextMenu, false}}).first().success &&
                        QFileInfo::exists(folderPath),
                    "Flatpak host menu with user edits is never removed");
    }

    // Shared catalog: parsed once, used by both platform backends.
    {
        const auto &catalog = ketupaview::platform::integrationCatalog();
        ok &= check(&catalog == &ketupaview::platform::integrationCatalog() &&
                        catalog.fileHandlerExtensions.contains(QStringLiteral("jpg")) &&
                        catalog.archiveExtensions.contains(QStringLiteral("zip")) &&
                        !catalog.associationMimes.isEmpty() && !catalog.imageMimes.isEmpty(),
                    "integration catalog is parsed once from the embedded file-types.json");
    }
    // Desktop-entry helpers used by the Linux backend.
    {
        using namespace ketupaview::platform::linux_detail;
        ok &= check(desktopExecQuote(QStringLiteral("/a$b\\c\"d`e")) ==
                        QStringLiteral("\"/a\\$b\\\\c\\\"d\\`e\""),
                    "desktop Exec arguments are quoted without the key-file escapes");
        ok &= check(execLineArgument(QStringLiteral("/a b/100%")) ==
                        QStringLiteral("\"/a b/100%%\""),
                    "desktop Exec arguments are quoted and percent-escaped");
        // Quoting escapes, then the key-file escapes (GLib rejects "\$").
        ok &= check(execLineArgument(QStringLiteral("/a$b\\c\"d`e")) ==
                        QStringLiteral("\"/a\\\\$b\\\\\\\\c\\\\\"d\\\\`e\""),
                    "desktop Exec arguments are escaped for the Desktop Entry key file");
        ok &= check(contextMenuLauncher("Exec=\"/old \\$path\" -- %F\n").path ==
                        QStringLiteral("/old $path"),
                    "a launcher written before the key-file escaping still reads back");
        const QByteArray body =
            "[Desktop Entry]\nX-KetupaView-Launcher=" +
            QByteArray("/opt/Keta View.AppImage")
                .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals) +
            "\nTerminal=false\n";
        ok &= check(launcherFromDesktopBody(body) == QStringLiteral("/opt/Keta View.AppImage") &&
                        launcherFromDesktopBody("X-KetupaView-Launcher=@@not-base64@@\n")
                            .isEmpty(),
                    "AppImage launcher metadata decodes exactly and rejects garbage");
    }
    return ok ? 0 : 1;
}
