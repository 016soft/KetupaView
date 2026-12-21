// The Windows registration components on their own. The owner identity is
// platform-neutral and runs everywhere. On Windows, the Explorer verbs and
// the portable Open With registration are exercised through a
// RegistryTestScope: every read and write goes to a temporary INI file,
// never the live registry. The end-to-end paths through IntegrationManager
// are in os_integration_tests; this covers the ownership refusals.
#include "platform/os_integration/integration_catalog.h"
#include "platform/os_integration/windows_registration_owner.h"

#ifdef Q_OS_WIN
#include "platform/os_integration/windows_context_menu.h"
#include "platform/os_integration/windows_portable_association.h"
#include "platform/os_integration/windows_registry.h"
#endif

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <iostream>

using namespace ketupaview::platform;
using namespace ketupaview::platform::windows_detail;

namespace {

bool check(bool condition, const char *message)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << message << '\n';
    return condition;
}

bool testOwnerIdentity(const QTemporaryDir &temporary)
{
    const QString path = temporary.filePath(QStringLiteral("Portable/KetupaView.exe"));
    const QString otherCase = temporary.filePath(QStringLiteral("Portable/ketupaview.EXE"));
    const QString otherCopy = temporary.filePath(QStringLiteral("Copy/KetupaView.exe"));
    const QString id = executableId(path);
    bool ok = check(QRegularExpression(QStringLiteral("^[0-9a-f]{16}$")).match(id).hasMatch(),
                    "the executable id is 16 lowercase hex digits");
    ok &= check(executableId(otherCase) == id,
                "one executable has one id however its path is cased");
    ok &= check(executableId(otherCopy) != id, "another copy gets another id");
    ok &= check(QDir::isAbsolutePath(normalizedExecutable(QStringLiteral("KetupaView.exe"))),
                "a relative executable path is made absolute");
    // Already written to users' registries: must never change.
    ok &= check(ownerValueName() == QStringLiteral("KetupaViewOwner"),
                "registrations keep recording their owner as KetupaViewOwner");
    return ok;
}

#ifdef Q_OS_WIN

QString copyExecutable(const QTemporaryDir &temporary, const QString &name)
{
    const QString path = temporary.filePath(name);
    if (!QFile::copy(QCoreApplication::applicationFilePath(), path)) {
        return {};
    }
    QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner);
    return path;
}

IntegrationOptions optionsFor(const QString &executable)
{
    IntegrationOptions options;
    options.executablePath = executable;
    return options;
}

QString folderVerbKey(const QString &executable)
{
    return registryPath(QStringLiteral("Directory\\shell\\KetupaView.ViewWithKetupaView.") +
                        executableId(executable));
}

bool testContextMenuOwnership(const QTemporaryDir &temporary, const QString &executable)
{
    const RegistryTestScope scope(temporary.filePath(QStringLiteral("context-menu.ini")));
    const WindowsContextMenu menu(optionsFor(executable));
    constexpr IntegrationFeature folders = IntegrationFeature::FolderContextMenu;
    bool ok = check(menu.inspect(folders).status == IntegrationStatus::Available &&
                        menu.inspect(folders).canModify,
                    "context menu: a group without verbs is available");
    QString error;
    ok &= check(menu.apply(folders, true, &error) && error.isEmpty() &&
                    menu.inspect(folders).status == IntegrationStatus::Enabled,
                "context menu: enabling writes an owned verb");
    const QString key = folderVerbKey(executable);
    ok &= check(readValue(key, ownerValueName()).string == normalizedExecutable(executable) &&
                    !readValue(key, QStringLiteral("KetupaViewEntryHash")).string.isEmpty(),
                "context menu: the verb records its owner and a digest of its values");

    // Someone edits the verb: it is no longer ours to change or remove.
    setString(key, QStringLiteral("MUIVerb"), QStringLiteral("Edited by hand"));
    const IntegrationState edited = menu.inspect(folders);
    ok &= check(edited.status == IntegrationStatus::Conflict && !edited.canModify,
                "context menu: an edited verb is reported as a conflict");
    error.clear();
    ok &= check(!menu.apply(folders, false, &error) && !error.isEmpty() && keyExists(key),
                "context menu: an edited verb is not removed");
    error.clear();
    ok &= check(!menu.apply(folders, true, &error) && !error.isEmpty() &&
                    readValue(key, QStringLiteral("MUIVerb")).string ==
                        QStringLiteral("Edited by hand"),
                "context menu: an edited verb is not overwritten");
    return ok;
}

// A verb left by a portable copy that moved away: removed when unmodified,
// kept (and enabling refused) when someone changed it.
bool testStaleContextVerbs(const QTemporaryDir &temporary, const QString &executable,
                           bool modifyStaleVerb)
{
    const QString iniName = modifyStaleVerb ? QStringLiteral("stale-modified.ini")
                                            : QStringLiteral("stale.ini");
    const RegistryTestScope scope(temporary.filePath(iniName));
    const QString moved = copyExecutable(temporary, QStringLiteral("Moved %1.exe")
                                                        .arg(modifyStaleVerb ? 1 : 0));
    constexpr IntegrationFeature folders = IntegrationFeature::FolderContextMenu;
    QString error;
    const bool registered =
        !moved.isEmpty() && WindowsContextMenu(optionsFor(moved)).apply(folders, true, &error);
    const QString staleKey = folderVerbKey(moved);
    const bool removed = QFile::remove(moved);
    if (modifyStaleVerb) {
        setString(staleKey + QStringLiteral("\\command"), {}, QStringLiteral("other.exe \"%1\""));
    }
    const WindowsContextMenu menu(optionsFor(executable));
    bool ok = check(registered && removed &&
                        menu.inspect(folders).status == IntegrationStatus::NeedsRepair,
                    "context menu: a moved copy's verb needs repair");
    error.clear();
    const bool enabled = menu.apply(folders, true, &error);
    if (modifyStaleVerb) {
        ok &= check(!enabled && !error.isEmpty() && keyExists(staleKey),
                    "context menu: a modified stale verb is left untouched");
    } else {
        ok &= check(enabled && !keyExists(staleKey) &&
                        menu.inspect(folders).status == IntegrationStatus::Enabled,
                    "context menu: enabling removes an unmodified stale verb");
    }
    return ok;
}

bool testPortableAssociation(const QTemporaryDir &temporary, const QString &executable)
{
    const QStringList extensions = integrationCatalog().fileHandlerExtensions;
    if (!check(!extensions.isEmpty(), "association: the catalog lists handler extensions")) {
        return false;
    }
    const RegistryTestScope scope(temporary.filePath(QStringLiteral("association.ini")));
    IntegrationOptions installed = optionsFor(executable);
    installed.windowsInstalled = true;
    QString error;
    bool ok = check(WindowsPortableAssociation(installed).inspect().status ==
                            IntegrationStatus::PackageManaged &&
                        !WindowsPortableAssociation(installed).apply(true, &error) &&
                        !error.isEmpty(),
                    "association: an installed copy leaves Open With to the installer");

    const WindowsPortableAssociation association(optionsFor(executable));
    error.clear();
    ok &= check(association.inspect().status == IntegrationStatus::Available &&
                    association.apply(true, &error) &&
                    association.inspect().status == IntegrationStatus::Enabled,
                "association: enabling registers the portable copy");
    const QString progPath = registryPath(QStringLiteral("KetupaView.Portable.") +
                                          executableId(executable) + QLatin1Char('.') +
                                          extensions.first());
    ok &= check(readValue(progPath, ownerValueName()).string ==
                    normalizedExecutable(executable),
                "association: every ProgID records its owner");
    const QString command = progPath + QStringLiteral("\\shell\\open\\command");
    setString(command, {}, QStringLiteral("other.exe \"%1\""));
    error.clear();
    ok &= check(!association.apply(false, &error) && !error.isEmpty() && keyExists(progPath) &&
                    readValue(QStringLiteral("Software\\RegisteredApplications"),
                              QStringLiteral("KetupaView.Portable.") + executableId(executable))
                        .exists,
                "association: a modified ProgID blocks removal and nothing is deleted");
    return ok;
}

bool testModifiedStaleAssociation(const QTemporaryDir &temporary, const QString &executable)
{
    if (integrationCatalog().fileHandlerExtensions.isEmpty()) {
        return false;
    }
    const RegistryTestScope scope(temporary.filePath(QStringLiteral("stale-association.ini")));
    const QString moved = copyExecutable(temporary, QStringLiteral("Moved association.exe"));
    QString error;
    const bool registered =
        !moved.isEmpty() && WindowsPortableAssociation(optionsFor(moved)).apply(true, &error);
    const bool removed = QFile::remove(moved);
    const QString movedId = executableId(moved);
    const QString progPath = registryPath(QStringLiteral("KetupaView.Portable.") + movedId +
                                          QLatin1Char('.') +
                                          integrationCatalog().fileHandlerExtensions.first());
    setString(progPath + QStringLiteral("\\DefaultIcon"), {}, QStringLiteral("other.ico"));
    const WindowsPortableAssociation association(optionsFor(executable));
    bool ok = check(registered && removed &&
                        association.inspect().status == IntegrationStatus::NeedsRepair,
                    "association: a moved copy's registration needs repair");
    error.clear();
    ok &= check(!association.apply(true, &error) && !error.isEmpty() &&
                    readValue(QStringLiteral("Software\\RegisteredApplications"),
                              QStringLiteral("KetupaView.Portable.") + movedId)
                        .exists &&
                    keyExists(progPath),
                "association: a stale registration with a modified ProgID is left untouched");
    return ok;
}

#endif // Q_OS_WIN

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    bool ok = testOwnerIdentity(temporary);
    // The registration components read the catalog directly, without an
    // IntegrationManager having registered its resource first.
    ok &= check(!integrationCatalog().fileHandlerExtensions.isEmpty() &&
                    !integrationCatalog().imageExtensions.isEmpty(),
                "the file-type catalog loads on its own");
#ifdef Q_OS_WIN
    const QString executable = copyExecutable(temporary, QStringLiteral("Ketupa View.exe"));
    if (executable.isEmpty()) {
        return 2;
    }
    ok &= testContextMenuOwnership(temporary, executable);
    ok &= testStaleContextVerbs(temporary, executable, false);
    ok &= testStaleContextVerbs(temporary, executable, true);
    ok &= testPortableAssociation(temporary, executable);
    ok &= testModifiedStaleAssociation(temporary, executable);
#endif
    return ok ? 0 : 1;
}
