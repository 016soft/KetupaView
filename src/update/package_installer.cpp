#include "package_installer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include <filesystem>
#include <memory>
#include <system_error>

namespace ketupaview::update {
namespace {

// A new AppImage that does not answer --version within this time is refused.
constexpr int AppImageVersionCheckTimeoutMilliseconds = 60000;
const QString WindowsStagingFolder = QStringLiteral("KetupaView-update");

} // namespace

QString stagingPath(const InstalledPackage &package, const Version &version)
{
    const QString assetName = releaseAssetName(package.kind, version);
    if (package.kind == PackageKind::WindowsInstaller) {
        return QDir(QDir::tempPath()).filePath(WindowsStagingFolder + QLatin1Char('/') + assetName);
    }
    return QFileInfo(package.targetPath).dir().filePath(
        QStringLiteral(".%1.part").arg(assetName));
}

bool canApplyUpdate(const InstalledPackage &package, QString *error)
{
    if (package.kind == PackageKind::WindowsInstaller) {
        // The installer itself asks for administrator rights when needed.
        if (!QDir(QDir::tempPath()).mkpath(WindowsStagingFolder)) {
            *error = QCoreApplication::translate("PackageInstaller", "Cannot create a folder for the download in %1.")
                         .arg(QDir::toNativeSeparators(QDir::tempPath()));
            return false;
        }
        return true;
    }
    const QFileInfo target(package.targetPath);
    if (!QFileInfo(target.absolutePath()).isWritable() || !target.isWritable()) {
        *error = QCoreApplication::translate("PackageInstaller", "KetupaView cannot replace %1 because you do not have permission to "
                           "change it or its folder.")
                     .arg(QDir::toNativeSeparators(package.targetPath));
        return false;
    }
    return true;
}

QStringList windowsInstallerArguments(const InstalledPackage &package, bool silent,
                                      const QString &relaunchExecutable, const QString &logPath)
{
    QStringList arguments;
    if (silent) {
        // A progress window without questions; the setup keeps the previous
        // installation's folder, language and tasks.
        arguments << QStringLiteral("/SILENT") << QStringLiteral("/SP-")
                  << QStringLiteral("/SUPPRESSMSGBOXES") << QStringLiteral("/CLOSEAPPLICATIONS");
    }
    arguments << QStringLiteral("/NORESTART")
              // Never install a second copy in the other scope.
              << (package.allUsers ? QStringLiteral("/ALLUSERS") : QStringLiteral("/CURRENTUSER"))
              << QStringLiteral("/LOG=%1").arg(QDir::toNativeSeparators(logPath))
              // ketupaview.iss waits for this process to exit, and starts
              // KetupaView again when the setup ends, successful or not.
              << QStringLiteral("/KETUPAVIEWUPDATE=1")
              << QStringLiteral("/KETUPAVIEWRELAUNCH=%1")
                     .arg(QDir::toNativeSeparators(relaunchExecutable));
    return arguments;
}

bool startWindowsInstaller(const QString &installerPath, const QStringList &arguments,
                           QString *error)
{
    if (!QProcess::startDetached(installerPath, arguments, QFileInfo(installerPath).absolutePath())) {
        *error = QCoreApplication::translate("PackageInstaller", "The installer could not be started.");
        return false;
    }
    return true;
}

bool versionOutputMatches(const QByteArray &output, const Version &expected)
{
    static const QRegularExpression line(QStringLiteral("^KetupaView (\\S+)$"),
                                         QRegularExpression::MultilineOption);
    auto matches = line.globalMatch(QString::fromUtf8(output).remove(QLatin1Char('\r')));
    while (matches.hasNext()) {
        const std::optional<Version> reported = parseVersion(matches.next().captured(1));
        if (reported && *reported == expected) {
            return true;
        }
    }
    return false;
}

void verifyAndReplaceAppImage(const QString &stagedPath, const QString &targetPath,
                              const Version &expectedVersion, QObject *context,
                              std::function<void(QString error)> done)
{
    auto reported = std::make_shared<bool>(false);
    auto report = [stagedPath, reported, done = std::move(done)](const QString &error) {
        if (*reported) {
            return;
        }
        *reported = true;
        if (!error.isEmpty()) {
            QFile::remove(stagedPath);
        }
        done(error);
    };
    QFile::setPermissions(stagedPath, QFile::permissions(stagedPath) | QFile::ReadOwner |
                                          QFile::ExeOwner | QFile::ReadGroup | QFile::ExeGroup |
                                          QFile::ReadOther | QFile::ExeOther);
    auto *process = new QProcess(context);
    process->setProcessEnvironment(appImageChildEnvironment(QProcessEnvironment::systemEnvironment()));
    QObject::connect(process, &QProcess::errorOccurred, context,
                     [process, report](QProcess::ProcessError processError) {
        if (processError == QProcess::FailedToStart) {
            report(QCoreApplication::translate("PackageInstaller", "The new version could not be started: %1")
                       .arg(process->errorString()));
            process->deleteLater();
        }
    });
    QObject::connect(process, &QProcess::finished, context,
                     [process, report, stagedPath, targetPath, expectedVersion](
                         int exitCode, QProcess::ExitStatus status) {
        process->deleteLater();
        const QByteArray output = process->readAllStandardOutput();
        if (status != QProcess::NormalExit || exitCode != 0 ||
            !versionOutputMatches(output, expectedVersion)) {
            report(QCoreApplication::translate("PackageInstaller", "The new version did not start correctly on this system, so "
                             "the current version was kept."));
            return;
        }
        // rename(2) replaces the old file in one step. A running AppImage
        // keeps its own (now unlinked) file open, so this process is safe.
        std::error_code renameError;
        std::filesystem::rename(QFile::encodeName(stagedPath).toStdString(),
                                QFile::encodeName(targetPath).toStdString(), renameError);
        if (renameError) {
            report(QCoreApplication::translate("PackageInstaller", "Cannot replace %1: %2")
                       .arg(QDir::toNativeSeparators(targetPath),
                            QString::fromLocal8Bit(renameError.message())));
            return;
        }
        report({});
    });
    QTimer::singleShot(AppImageVersionCheckTimeoutMilliseconds, process, [process] {
        process->kill();
    });
    process->start(stagedPath, {QStringLiteral("--version")});
}

QProcessEnvironment appImageChildEnvironment(const QProcessEnvironment &current)
{
    QProcessEnvironment environment = current;
    const QString appDir = current.value(QStringLiteral("APPDIR"));
    for (const char *name : {"APPDIR", "APPIMAGE", "ARGV0", "OWD"}) {
        environment.remove(QString::fromLatin1(name));
    }
    if (appDir.isEmpty()) {
        return environment;
    }
    const QString mount = QDir::cleanPath(appDir);
    const auto insideMount = [&mount](const QString &entry) {
        const QString cleaned = QDir::cleanPath(entry);
        return cleaned == mount || cleaned.startsWith(mount + QLatin1Char('/'));
    };
    // AppRun prepends the mount to search paths (PATH, LD_LIBRARY_PATH,
    // XDG_DATA_DIRS, ...) and sets others to it (QT_PLUGIN_PATH, ...).
    for (const QString &name : environment.keys()) {
        const QStringList entries = environment.value(name).split(QLatin1Char(':'));
        QStringList kept;
        for (const QString &entry : entries) {
            if (!insideMount(entry)) {
                kept.push_back(entry);
            }
        }
        if (kept.size() == entries.size()) {
            continue;
        }
        if (kept.isEmpty() || (kept.size() == 1 && kept.front().isEmpty())) {
            environment.remove(name);
        } else {
            environment.insert(name, kept.join(QLatin1Char(':')));
        }
    }
    return environment;
}

bool startAppImage(const QString &appImagePath)
{
    QProcess process;
    process.setProgram(appImagePath);
    process.setProcessEnvironment(
        appImageChildEnvironment(QProcessEnvironment::systemEnvironment()));
    const QString originalDirectory = qEnvironmentVariable("OWD");
    process.setWorkingDirectory(originalDirectory.isEmpty() ? QDir::homePath()
                                                            : originalDirectory);
    return process.startDetached();
}

} // namespace ketupaview::update
