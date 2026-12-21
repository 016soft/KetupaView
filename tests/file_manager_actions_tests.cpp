// Linux file-manager context menus beyond the Dolphin/Nautilus basics in
// os_integration_tests: the Nemo actions and the Caja script, their state,
// repair after an upgrade, handover, the Flatpak commands, and how GLib and
// /bin/sh read the generated command lines. Every file goes to temporary
// XDG roots; the live desktop is never touched.

#include "platform/os_integration/integration_manager.h"
#include "platform/os_integration/linux_desktop_entries.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTextStream>

using namespace ketupaview::platform;

namespace {

constexpr auto images = IntegrationFeature::ImageAndCbzContextMenu;
constexpr auto archives = IntegrationFeature::ZipAnd7zContextMenu;
constexpr auto folders = IntegrationFeature::FolderContextMenu;

bool check(bool condition, const char *message)
{
    QTextStream stream(condition ? stdout : stderr);
    stream << (condition ? "PASS: " : "FAIL: ") << message << Qt::endl;
    return condition;
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(contents) == contents.size();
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

bool applied(const IntegrationManager &manager, const QVector<IntegrationRequest> &requests)
{
    bool ok = true;
    for (const IntegrationResult &result : manager.apply(requests)) {
        if (!result.success) {
            QTextStream(stderr) << "integration error: " << result.diagnostic << Qt::endl;
            ok = false;
        }
    }
    return ok;
}

// A launcher that records its arguments, one per line, next to itself.
bool writeRecordingLauncher(const QString &path)
{
    return writeFile(path, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$0.args\"\n") &&
           QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner);
}

// Runs a generated script as Caja or Nautilus would, from `directory` with
// the selection in `variable` and the file names as arguments.
QByteArray runScript(const QString &script, const QString &launcher, const QString &variable,
                     const QString &selectedPath)
{
    QFile::remove(launcher + QStringLiteral(".args"));
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("NAUTILUS_SCRIPT_SELECTED_FILE_PATHS"));
    environment.remove(QStringLiteral("CAJA_SCRIPT_SELECTED_FILE_PATHS"));
    environment.insert(variable, selectedPath + QStringLiteral("\n/second/selection\n"));
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(QFileInfo(selectedPath).absolutePath());
    // The ownership header comes before "#!/bin/sh", so execve() refuses the
    // file (ENOEXEC) and GLib's g_spawn, which both file managers use, runs
    // it with /bin/sh instead; so does this test.
    process.start(QStringLiteral("/bin/sh"), {script, QFileInfo(selectedPath).fileName()});
    if (!process.waitForStarted(3000) || !process.waitForFinished(10000) ||
        process.exitCode() != 0) {
        QTextStream(stderr) << process.readAllStandardError() << Qt::endl;
        return {};
    }
    return readAll(launcher + QStringLiteral(".args"));
}

// GLib's reading of Exec (tests/key_file_exec_check.py); skipped without
// Python or PyGObject.
bool glibReadsExec(const QStringList &checker, const QString &file, const QString &group,
                   const QString &program, const QString &selected)
{
    if (checker.size() != 2) {
        QTextStream(stdout) << "SKIP: no Python key-file checker given" << Qt::endl;
        return true;
    }
    QProcess process;
    process.start(checker.at(0), {checker.at(1), file, group, program, selected});
    const bool finished = process.waitForStarted(5000) && process.waitForFinished(15000);
    QTextStream(stdout) << process.readAllStandardOutput();
    return finished && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Q_INIT_RESOURCE(ketupaview);
    const QStringList checker = application.arguments().mid(1, 2);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    const QString dataHome = temporary.filePath(QStringLiteral("data home"));
    const QString configHome = temporary.filePath(QStringLiteral("config home"));
    const QString launcher = temporary.filePath(QStringLiteral("Ketupa View & ' $ \\ \" `x` 50%.AppImage"));
    if (!writeRecordingLauncher(launcher)) {
        return 2;
    }
    IntegrationOptions options;
    options.dataHome = dataHome;
    options.configHome = configHome;
    options.executablePath = launcher;
    options.forceFilesystemBackend = true;
    options.appImage = true;
    const IntegrationManager manager(options);
    bool ok = true;

    const QString nemoImages = dataHome + QStringLiteral("/nemo/actions/ketupaview-images-cbz.nemo_action");
    const QString nemoArchives = dataHome + QStringLiteral("/nemo/actions/ketupaview-zip-7z.nemo_action");
    const QString nemoFolders = dataHome + QStringLiteral("/nemo/actions/ketupaview-folders.nemo_action");
    const QString dolphinImages = dataHome + QStringLiteral("/kio/servicemenus/ketupaview-images-cbz.desktop");
    const QString caja = configHome + QStringLiteral("/caja/scripts/View with KetupaView");
    const QString nautilus = dataHome + QStringLiteral("/nautilus/scripts/View with KetupaView");

    ok &= check(applied(manager, {{images, true}, {folders, true}}) &&
                    QFileInfo::exists(nemoImages) && QFileInfo::exists(nemoFolders) &&
                    !QFileInfo::exists(nemoArchives) && QFileInfo(caja).isExecutable(),
                "enabling groups writes a Nemo action per group and the Caja script");
    ok &= check(state(manager, images).status == IntegrationStatus::Enabled &&
                    state(manager, folders).status == IntegrationStatus::Enabled &&
                    state(manager, archives).status == IntegrationStatus::Available,
                "state is read back from all four file managers' files");

    const QByteArray imageAction = readAll(nemoImages);
    const QByteArray folderAction = readAll(nemoFolders);
    ok &= check(imageAction.contains("\n[Nemo Action]\n") &&
                    imageAction.contains("\nName=View with KetupaView\n") &&
                    imageAction.contains("\nSelection=notnone\n") &&
                    imageAction.contains("\nIcon-Name=ketupaview-menu-") &&
                    imageAction.contains("image/heic;") &&
                    imageAction.contains("application/vnd.comicbook+zip;") &&
                    !imageAction.contains("application/zip;") &&
                    imageAction.contains("' -- %F\n"),
                "the image Nemo action uses Nemo's keys, the group's MIME types and -- %F");
    ok &= check(folderAction.contains("\nExtensions=dir;\n") &&
                    !folderAction.contains("Mimetypes="),
                "the folder Nemo action uses Nemo's dir extension");
    ok &= check(linux_detail::contextMenuLauncher(imageAction).path == launcher &&
                    linux_detail::contextMenuLauncher(readAll(caja)).path == launcher,
                "the launcher is read back from the Nemo action and the Caja script");

    const QString selected = temporary.filePath(QStringLiteral("-dash 'quote' $HOME 100%.jpg"));
    ok &= check(writeFile(selected, "x"), "a selection with awkward characters exists");
    ok &= check(glibReadsExec(checker, nemoImages, QStringLiteral("Nemo Action"), launcher, selected) &&
                    glibReadsExec(checker, dolphinImages,
                                  QStringLiteral("Desktop Action ViewWithKetupaView"), launcher, selected),
                "GLib splits the Nemo and Dolphin Exec into the launcher, -- and the path");
    const QByteArray expectedArguments =
        "--context-menu\n--\n" + selected.toUtf8() + '\n';
    ok &= check(readAll(caja).contains("${CAJA_SCRIPT_SELECTED_FILE_PATHS:-}") &&
                    runScript(caja, launcher, QStringLiteral("CAJA_SCRIPT_SELECTED_FILE_PATHS"),
                              selected) == expectedArguments,
                "the Caja script passes Caja's first selected path after --");
    ok &= check(runScript(nautilus, launcher, QStringLiteral("NAUTILUS_SCRIPT_SELECTED_FILE_PATHS"),
                          selected) == expectedArguments,
                "the Nautilus script passes Nautilus's first selected path after --");

    // An older version wrote only Dolphin and Nautilus: the rows need repair,
    // and the next context-menu save adds the missing entries to every
    // enabled group, not only the one it changes.
    ok &= check(QFile::remove(nemoImages) && QFile::remove(nemoFolders) && QFile::remove(caja),
                "the Nemo and Caja entries are removed as before an upgrade");
    const IntegrationState upgraded = state(manager, images);
    ok &= check(upgraded.status == IntegrationStatus::NeedsRepair && upgraded.enabled &&
                    upgraded.explanation.contains(QStringLiteral("Nemo, Caja")),
                "missing Nemo and Caja entries are named and need repair");
    ok &= check(applied(manager, {{archives, true}}) && QFileInfo::exists(nemoImages) &&
                    QFileInfo::exists(nemoFolders) && QFileInfo::exists(nemoArchives) &&
                    QFileInfo::exists(caja) &&
                    state(manager, images).status == IntegrationStatus::Enabled &&
                    state(manager, folders).status == IntegrationStatus::Enabled,
                "any context-menu save completes the enabled groups");

    // An edited Nemo action blocks its group and is never replaced.
    const QByteArray edited = readAll(nemoArchives) + "Comment=mine\n";
    ok &= check(writeFile(nemoArchives, edited) &&
                    state(manager, archives).status == IntegrationStatus::Conflict &&
                    !applied(manager, {{archives, false}}) && readAll(nemoArchives) == edited,
                "an edited Nemo action is a conflict and stays untouched");
    ok &= check(QFile::remove(nemoArchives), "the edited Nemo action is cleaned up");

    // Another installation takes over the whole set, including Nemo and Caja.
    const QString otherLauncher = temporary.filePath(QStringLiteral("Other KetupaView.AppImage"));
    IntegrationOptions otherOptions = options;
    otherOptions.executablePath = otherLauncher;
    const IntegrationManager other(otherOptions);
    ok &= check(writeRecordingLauncher(otherLauncher) &&
                    state(other, folders).status == IntegrationStatus::OtherInstallation &&
                    applied(other, {{archives, true}}) &&
                    readAll(nemoFolders).contains("Other KetupaView.AppImage") &&
                    readAll(caja).contains("Other KetupaView.AppImage") &&
                    QDir(configHome + QStringLiteral("/caja/scripts")).entryList(QDir::Files).size() == 1 &&
                    state(other, images).status == IntegrationStatus::Enabled,
                "a handover moves the Nemo actions and the Caja script to the new owner");
    ok &= check(applied(other, {{images, false}, {archives, false}, {folders, false}}) &&
                    QDir(dataHome + QStringLiteral("/nemo/actions")).isEmpty() &&
                    QDir(configHome + QStringLiteral("/caja/scripts")).isEmpty() &&
                    QDir(dataHome + QStringLiteral("/kio/servicemenus")).isEmpty(),
                "turning every group off removes all owned context-menu files");

    // The Flatpak starts its exported ID with document-portal forwarding.
    {
        IntegrationOptions flatpak = options;
        flatpak.dataHome = temporary.filePath(QStringLiteral("flatpak data"));
        flatpak.configHome = temporary.filePath(QStringLiteral("flatpak config"));
        flatpak.flatpak = true;
        const IntegrationManager flatpakManager(flatpak);
        const bool written = applied(flatpakManager, {{images, true}});
        const QByteArray action = readAll(flatpak.dataHome +
            QStringLiteral("/nemo/actions/ketupaview-images-cbz.nemo_action"));
        const QByteArray script = readAll(flatpak.configHome +
            QStringLiteral("/caja/scripts/View with KetupaView"));
        ok &= check(written &&
                        action.contains("\nExec=flatpak run --file-forwarding com.ketupaview.KetupaView -- @@ %F @@\n") &&
                        action.contains("\nIcon-Name=com.ketupaview.KetupaView\n") &&
                        script.contains("\nexec flatpak run --file-forwarding com.ketupaview.KetupaView --context-menu -- @@ \"$selected\" @@\n") &&
                        linux_detail::contextMenuLauncher(action).flatpak,
                    "the Flatpak Nemo action and Caja script use file forwarding");
    }

    // Options that only isolate the data home keep Caja inside it.
    {
        IntegrationOptions dataOnly = options;
        dataOnly.dataHome = temporary.filePath(QStringLiteral("data only"));
        dataOnly.configHome.clear();
        const bool written = applied(IntegrationManager(dataOnly), {{folders, true}});
        ok &= check(written && QFileInfo::exists(dataOnly.dataHome +
                        QStringLiteral("/.config-home/caja/scripts/View with KetupaView")),
                    "an injected data home without a config home keeps Caja's script inside it");
    }
    return ok ? 0 : 1;
}
