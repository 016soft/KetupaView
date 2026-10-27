#include "platform/os_integration/integration_manager.h"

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

using namespace ketupaview::platform;

namespace {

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

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Q_INIT_RESOURCE(ketupaview);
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
                !imageMenuContents.contains("application/vnd.rar") &&
                !imageMenuContents.contains("application/zip"),
                "image service menu includes CBZ/CBR without general archive MIME types");
    ok &= check(imageMenuContents.contains("Type=Service") &&
                imageMenuContents.contains("X-KDE-ServiceTypes=KonqPopupMenu/Plugin") &&
                imageMenuContents.contains("[Desktop Action ViewWithKetupaView]") &&
                imageMenuContents.contains("Exec=\"") &&
                imageMenuContents.contains("Icon=ketupaview-menu-"),
                "Dolphin service menu follows KDE's Service/action format with a dedicated icon name");
    const QStringList contextIconNames = QDir(dataHome + QStringLiteral("/icons/hicolor/512x512/apps"))
        .entryList({QStringLiteral("ketupaview-menu-*.png")}, QDir::Files);
    bool contextIconMatchesResource = contextIconNames.size() == 1;
    if (contextIconMatchesResource) {
        QFile icon(dataHome + QStringLiteral("/icons/hicolor/512x512/apps/") +
                   contextIconNames.front());
        QFile expectedIcon(QStringLiteral(":/icons/ketupaview.png"));
        contextIconMatchesResource = icon.open(QIODevice::ReadOnly) &&
                                     expectedIcon.open(QIODevice::ReadOnly) &&
                                     icon.readAll() == expectedIcon.readAll() &&
                                     imageMenuContents.contains(
                                         "Icon=" + QFileInfo(contextIconNames.front())
                                                      .completeBaseName().toUtf8());
    }
    ok &= check(contextIconMatchesResource,
                "Dolphin icon is installed in the isolated user hicolor icon theme");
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
                    body.contains("-- \"$selected\"") &&
                    body.contains("zip|7z|rar) group=archives") &&
                    body.contains("cbr) group=images"),
                    "Nautilus script safely quotes paths and refuses disabled groups");
    } else {
        ok &= check(false, "Nautilus script was generated");
    }
    ok &= check(validateShellFile(nautilus), "generated Nautilus script passes the host shell syntax check");

    QFile priorNautilus(nautilus);
    bool priorScriptWritten = false;
    if (priorNautilus.open(QIODevice::ReadOnly)) {
        const QByteArray owned = priorNautilus.readAll();
        priorNautilus.close();
        const qsizetype newline = owned.indexOf('\n');
        if (newline < 0) {
            return 1;
        }
        const QByteArray oldOwner = owned.left(newline);
        QByteArray oldBody = owned.mid(newline + 1);
        oldBody.replace("zip|7z|rar", "zip|7z");
        oldBody.replace("|cbr) group=images", ") group=images");
        const qsizetype ownerStart = oldOwner.indexOf(" owner=");
        if (ownerStart >= 0 && priorNautilus.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            const QByteArray owner = oldOwner.mid(ownerStart + 7);
            const QByteArray versionOneMarker =
                "# KetupaView-OS-Integration v1 sha256=" +
                QCryptographicHash::hash(oldBody, QCryptographicHash::Sha256).toHex() +
                " owner=" + owner + '\n';
            priorScriptWritten = priorNautilus.write(versionOneMarker + oldBody) ==
                                 versionOneMarker.size() + oldBody.size();
            priorNautilus.close();
        }
    }
    const bool repairedPriorScript = priorScriptWritten &&
        allSucceeded(apply(manager, {{IntegrationFeature::ImageAndCbzContextMenu, true}}));
    QFile upgradedNautilus(nautilus);
    QByteArray upgradedScriptContents;
    if (upgradedNautilus.open(QIODevice::ReadOnly)) {
        upgradedScriptContents = upgradedNautilus.readAll();
        upgradedNautilus.close();
    }
    const bool currentScriptHasNewTypes = upgradedScriptContents.contains("zip|7z|rar") &&
                                           upgradedScriptContents.contains("cbr) group=images");
    ok &= check(repairedPriorScript && currentScriptHasNewTypes,
                "owned pre-RAR/CBR Nautilus script upgrades atomically when its group is re-enabled");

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
    const auto otherInstallAttempt = apply(otherManager, {
        {IntegrationFeature::ImageAndCbzContextMenu, true}});
    ok &= check(otherCopied && !allSucceeded(otherInstallAttempt) &&
                !QFileInfo::exists(dolphinImages),
                "a second KetupaView path cannot overwrite or partially claim the first install's shared Nautilus script");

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
            noArchiveAssociation = registeredContents.contains("%F") &&
                registeredContents.contains("application/vnd.comicbook+zip") &&
                registeredContents.contains("application/vnd.comicbook-rar") &&
                !registeredContents.contains("application/zip") &&
                !registeredContents.contains("application/x-7z-compressed") &&
                !registeredContents.contains("application/vnd.rar") &&
                !registeredContents.contains("inode/directory");
        }
    }
    ok &= check(noArchiveAssociation,
                "Open With registration advertises images, CBZ and CBR only and never changes defaults");
    ok &= check(registeredContents.count("StartupWMClass=KetupaView\n") == 1 &&
                !registeredContents.contains("StartupWMClass=ketupaview"),
                "Open With desktop entry matches Qt/XCB WM_CLASS used by Plasma");
    bool registeredIconResolvable = !registeredDesktopPath.isEmpty();
    if (registeredIconResolvable) {
        const QString iconName = QFileInfo(registeredDesktopPath).completeBaseName();
        const QString iconPath = dataHome + QStringLiteral("/icons/hicolor/512x512/apps/") +
                                 iconName + QStringLiteral(".png");
        QFile icon(iconPath);
        QFile expectedIcon(QStringLiteral(":/icons/ketupaview.png"));
        registeredIconResolvable =
            registeredContents.contains((QStringLiteral("Icon=") + iconName + QLatin1Char('\n')).toUtf8()) &&
            icon.open(QIODevice::ReadOnly) &&
            expectedIcon.open(QIODevice::ReadOnly) &&
            icon.readAll() == expectedIcon.readAll();
    }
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
                            registeredIconResolvable &&
                            state(manager, IntegrationFeature::ImageAndCbzAssociation).status ==
                                IntegrationStatus::Enabled;
                    }
                }
            }
        }
    }
    ok &= check(legacyClassUpgraded,
                "re-enabling an owned legacy Open With entry upgrades WM_CLASS in place");
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzAssociation, false}})) &&
                QDir(applications).entryList({QStringLiteral("ketupaview-user-*.desktop")},
                                             QDir::Files).isEmpty(),
                "removal deletes only the owned optional desktop entry");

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
    ok &= check(repaired && repairedDesktopNames.size() == 1 &&
                repairedDesktopNames.front() != oldDesktopNames.value(0),
                "explicitly re-enabling Open With replaces only a stale owned AppImage entry");
    ok &= check(allSucceeded(apply(manager, {
                    {IntegrationFeature::ImageAndCbzAssociation, false}})),
                "repaired AppImage association remains removable");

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
    const bool iconPresent = QDir(iconLifecycleDirectory)
        .entryList({QStringLiteral("ketupaview-menu-*.png")}, QDir::Files).size() == 1;
    const bool iconDisable = allSucceeded(apply(iconLifecycleManager, {
        {IntegrationFeature::FolderContextMenu, false}}));
    ok &= check(iconEnable && iconPresent && iconDisable &&
                QDir(iconLifecycleDirectory)
                    .entryList({QStringLiteral("ketupaview-menu-*.png")}, QDir::Files).isEmpty(),
                "user hicolor icon is added with a context action and removed with the final action");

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

    return ok ? 0 : 1;
}
