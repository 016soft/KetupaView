// The updater's decisions without network or UI: versions, the GitHub release
// JSON, package names, checksums, the AppImage marker, installer arguments
// and the environment for starting another AppImage.

#include "update/flatpak_update_dialog.h"
#include "update/installed_package.h"
#include "update/package_installer.h"
#include "update/update_release.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

using namespace ketupaview::update;

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

QByteArray releaseJson(const QString &tag, bool draft = false, bool prerelease = false)
{
    return QStringLiteral(R"({
        "tag_name": "%1", "draft": %2, "prerelease": %3,
        "html_url": "https://github.com/016soft/KetupaView/releases/tag/%1",
        "body": "## Changes\n- Faster.\n\n<!-- build-info -->\n## Build information\nsecret",
        "assets": [
          {"name": "KetupaView-1.2.0-Windows-x64-Setup.exe", "size": 100,
           "url": "https://api.github.com/repos/016soft/KetupaView/releases/assets/1",
           "browser_download_url": "https://github.com/016soft/KetupaView/releases/download/v1.2.0/KetupaView-1.2.0-Windows-x64-Setup.exe",
           "digest": "sha256:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"},
          {"name": "KetupaView-1.2.0-Linux-x86_64.AppImage", "size": 200,
           "url": "https://api.github.com/repos/016soft/KetupaView/releases/assets/2",
           "browser_download_url": "https://example.invalid/b"},
          {"name": "SHA256SUMS.txt", "size": 300,
           "url": "https://api.github.com/repos/016soft/KetupaView/releases/assets/3",
           "browser_download_url": "https://example.invalid/c"}
        ]})")
        .arg(tag, draft ? QStringLiteral("true") : QStringLiteral("false"),
             prerelease ? QStringLiteral("true") : QStringLiteral("false"))
        .toUtf8();
}

bool testVersions()
{
    bool ok = true;
    ok &= check(parseVersion(QStringLiteral("1.2.3")) == Version{1, 2, 3}, "plain version parses");
    ok &= check(parseVersion(QStringLiteral("v0.10.0")) == Version{0, 10, 0}, "v-prefixed version parses");
    ok &= check(!parseVersion(QStringLiteral("1.02.3")), "leading zero is refused");
    ok &= check(!parseVersion(QStringLiteral("1.2.3-beta")), "prerelease suffix is refused");
    ok &= check(!parseVersion(QStringLiteral("1.2")), "two components are refused");
    ok &= check(!parseVersion(QStringLiteral("70000.0.0")), "component above 65535 is refused");
    ok &= check(Version{0, 10, 0} > Version{0, 9, 9}, "versions compare numerically");
    ok &= check(Version{1, 0, 0} > Version{0, 99, 99}, "major version dominates");
    return ok;
}

bool testPackageNames()
{
    bool ok = true;
    const Version version{0, 2, 0};
    // The names publish-release.py's PACKAGES table gives the release files.
    ok &= check(releaseAssetName(PackageKind::WindowsInstaller, version) ==
                    QStringLiteral("KetupaView-0.2.0-Windows-x64-Setup.exe"),
                "Windows installer release name");
    ok &= check(releaseAssetName(PackageKind::LinuxAppImage, version) ==
                    QStringLiteral("KetupaView-0.2.0-Linux-x86_64.AppImage"),
                "AppImage release name");
    ok &= check(releaseAssetName(PackageKind::LinuxAppImageLegacy, version) ==
                    QStringLiteral("KetupaView-0.2.0-Linux-x86_64-Legacy.AppImage"),
                "Legacy AppImage release name");
    ok &= check(releaseAssetName(PackageKind::LinuxFlatpak, version) ==
                    QStringLiteral("KetupaView-0.2.0-Linux-x86_64.flatpak"),
                "Flatpak release name");
    for (const PackageKind kind : {PackageKind::WindowsInstaller, PackageKind::LinuxAppImage,
                                   PackageKind::LinuxAppImageLegacy, PackageKind::LinuxFlatpak}) {
        ok &= check(packageKindFromId(packageKindId(kind)) == kind, "package id round-trips");
    }
    ok &= check(!packageKindFromId(QStringLiteral("windows-portable")),
                "the portable ZIP is not a self-updating package");
    return ok;
}

bool testFlatpak()
{
    bool ok = true;
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("flatpak-info"));
    const auto read = [&path](const QByteArray &name, const QByteArray &appPath) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return std::optional<InstalledPackage>();
        }
        file.write("[Application]\nname=" + name +
                   "\nruntime=runtime/org.kde.Platform/x86_64/6.11\n\n[Instance]\n"
                   "instance-id=1\napp-path=" + appPath + "\nbranch=master\n\n[Context]\napp-path=/x\n");
        file.close();
        return readFlatpakInfo(path);
    };
    ok &= check(!readFlatpakInfo(path), "no Flatpak info file: not a Flatpak");
    const auto user = read("com.ketupaview.KetupaView", "/home/a, b/.local/share/flatpak/app/x/files");
    ok &= check(user && user->kind == PackageKind::LinuxFlatpak && !user->allUsers &&
                    user->targetPath == QStringLiteral("/home/a, b/.local/share/flatpak/app/x/files"),
                "a user installation of the Flatpak is recognised");
    const auto system = read("com.ketupaview.KetupaView", "/var/lib/flatpak/app/x/files");
    ok &= check(system && system->allUsers, "a system installation of the Flatpak is recognised");
    ok &= check(system && !system->replacesItself(), "the Flatpak does not replace itself");
    ok &= check(!read("org.example.Other", "/var/lib/flatpak/app/x/files"), "another Flatpak is refused");

    ok &= check(flatpakUpdateCommands(Version{1, 2, 0}, false) ==
                    QStringLiteral(
                        "curl -fL -o ~/KetupaView-1.2.0-Linux-x86_64.flatpak "
                        "https://github.com/016soft/KetupaView/releases/download/v1.2.0/"
                        "KetupaView-1.2.0-Linux-x86_64.flatpak &&\n"
                        "flatpak install --user ~/KetupaView-1.2.0-Linux-x86_64.flatpak &&\n"
                        "rm ~/KetupaView-1.2.0-Linux-x86_64.flatpak"),
                "the commands download, install and clean up the new bundle");
    ok &= check(flatpakUpdateCommands(Version{1, 2, 0}, true)
                    .contains(QStringLiteral("flatpak install --system ")),
                "a system installation is updated system-wide");
    return ok;
}

bool testReleaseParsing()
{
    bool ok = true;
    QString error;
    const std::optional<ReleaseInfo> release = parseRelease(releaseJson(QStringLiteral("v1.2.0")), &error);
    ok &= check(release.has_value(), "published release parses");
    if (!release) {
        return false;
    }
    ok &= check(release->version == Version{1, 2, 0}, "release version comes from the tag");
    ok &= check(release->notes == QStringLiteral("## Changes\n- Faster."),
                "notes stop at the build-info marker");
    ok &= check(release->assets.size() == 3, "all assets are read");
    ok &= check(release->assets.front().sha256 == QString(64, QLatin1Char('a')),
                "GitHub digest becomes lower-case SHA-256");
    ok &= check(!parseRelease(releaseJson(QStringLiteral("v1.2.0"), true), &error),
                "draft is refused");
    ok &= check(!parseRelease(releaseJson(QStringLiteral("v1.2.0"), false, true), &error),
                "prerelease is refused");
    ok &= check(parseRelease(releaseJson(QStringLiteral("v1.2.0"), false, true), &error,
                             PrereleasePolicy::Accept).has_value(),
                "prerelease is accepted for a forced update");
    ok &= check(!parseRelease(releaseJson(QStringLiteral("v1.2.0"), true), &error,
                              PrereleasePolicy::Accept),
                "draft is refused for a forced update too");
    ok &= check(!parseRelease(releaseJson(QStringLiteral("1.2.0")), &error),
                "tag without v prefix is refused");
    ok &= check(!parseRelease("not json", &error), "invalid JSON is refused");

    const ReleaseEvaluation older = evaluateRelease(*release, Version{1, 2, 0},
                                                    PackageKind::WindowsInstaller);
    ok &= check(older.comparison == ReleaseComparison::UpToDate, "same version is up to date");
    const ReleaseEvaluation windows = evaluateRelease(*release, Version{1, 1, 9},
                                                      PackageKind::WindowsInstaller);
    ok &= check(windows.comparison == ReleaseComparison::Newer && windows.offer &&
                    windows.offer->package.size == 100 && windows.offer->checksums,
                "newer release offers the installer and its checksums");
    const ReleaseEvaluation legacy = evaluateRelease(*release, Version{1, 1, 9},
                                                     PackageKind::LinuxAppImageLegacy);
    ok &= check(legacy.comparison == ReleaseComparison::NewerWithoutPackage,
                "a release without the Legacy AppImage is newer but not installable");
    const ReleaseEvaluation portable = evaluateRelease(*release, Version{1, 1, 9}, std::nullopt);
    ok &= check(portable.comparison == ReleaseComparison::NewerWithoutPackage,
                "a package that cannot update itself is only told about the release");
    return ok;
}

bool testChecksums()
{
    bool ok = true;
    const QString a(64, QLatin1Char('a'));
    const QString b(64, QLatin1Char('b'));
    const QByteArray sums = "\xEF\xBB\xBF" + a.toUpper().toLatin1() +
                            "  KetupaView-1.2.0-Windows-x64-Setup.exe\r\n" + b.toLatin1() +
                            " *KetupaView-1.2.0-Linux-x86_64.AppImage\nnot a line\n";
    const QHash<QString, QString> parsed = parseSha256Sums(sums);
    ok &= check(parsed.value(QStringLiteral("KetupaView-1.2.0-Windows-x64-Setup.exe")) == a,
                "checksum with BOM, CRLF and upper case is read");
    ok &= check(parsed.value(QStringLiteral("KetupaView-1.2.0-Linux-x86_64.AppImage")) == b,
                "binary-mode '*name' checksum is read");
    ok &= check(parsed.size() == 2, "lines that are not checksums are ignored");

    UpdateOffer offer;
    offer.package.name = QStringLiteral("KetupaView-1.2.0-Windows-x64-Setup.exe");
    QString error;
    offer.package.sha256 = a;
    ok &= check(expectedPackageSha256(offer, sums, &error) == a, "agreeing checksums are accepted");
    ok &= check(expectedPackageSha256(offer, {}, &error) == a, "GitHub digest alone is enough");
    offer.package.sha256 = b;
    ok &= check(!expectedPackageSha256(offer, sums, &error), "disagreeing checksums are refused");
    offer.package.sha256.clear();
    ok &= check(expectedPackageSha256(offer, sums, &error) == a, "SHA256SUMS.txt alone is enough");
    ok &= check(!expectedPackageSha256(offer, {}, &error), "a package without checksum is refused");
    return ok;
}

bool writeMarker(const QString &binDirectory, const QByteArray &contents)
{
    QDir().mkpath(QDir(binDirectory).filePath(QStringLiteral("../share/ketupaview")));
    QFile file(QDir(binDirectory).filePath(QLatin1String(AppImageMarkerRelativePath)));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(contents) == contents.size();
}

bool testMarkerAndPaths()
{
    bool ok = true;
    QTemporaryDir directory;
    const QString bin = directory.filePath(QStringLiteral("usr/bin"));
    QDir().mkpath(bin);
    const QString executable = bin + QStringLiteral("/ketupaview");
    ok &= check(!readAppImageMarker(executable), "a missing executable has no marker");
    QFile executableFile(executable);
    ok &= check(executableFile.open(QIODevice::WriteOnly), "test executable is created");
    executableFile.close();
    ok &= check(!readAppImageMarker(executable), "no marker: no self-update");
    writeMarker(bin, R"({"schema_version": 1, "package": "linux-appimage-legacy"})");
    ok &= check(readAppImageMarker(executable) == PackageKind::LinuxAppImageLegacy, "Legacy marker is read");
#if defined(Q_OS_UNIX)
    // How every AppImage starts: AppRun runs this link in the AppDir root.
    const QString launcher = directory.filePath(QStringLiteral("AppRun.wrapped"));
    ok &= check(QFile::link(QStringLiteral("usr/bin/ketupaview"), launcher) &&
                    readAppImageMarker(launcher) == PackageKind::LinuxAppImageLegacy,
                "the marker is found when started through AppRun.wrapped");
#endif
    writeMarker(bin, R"({"schema_version": 1, "package": "windows-installer"})");
    ok &= check(!readAppImageMarker(executable), "a Windows package kind in an AppImage is refused");
    writeMarker(bin, R"({"schema_version": 1, "package": "linux-flatpak"})");
    ok &= check(!readAppImageMarker(executable), "a Flatpak package kind in an AppImage is refused");
    writeMarker(bin, R"({"schema_version": 2, "package": "linux-appimage"})");
    ok &= check(!readAppImageMarker(executable), "unknown marker schema is refused");

    ok &= check(sameWindowsDirectory(QStringLiteral("C:\\Program Files\\KetupaView\\"),
                                     QStringLiteral("c:/program files/ketupaview")),
                "install path comparison ignores case and separators");
    ok &= check(!sameWindowsDirectory(QStringLiteral("C:\\Program Files\\KetupaView"),
                                      QStringLiteral("C:/Users/me/KetupaView")),
                "a portable copy elsewhere is not the installation");
    ok &= check(!sameWindowsDirectory({}, QStringLiteral("C:/x")), "empty install path never matches");

    const InstalledPackage appImage{PackageKind::LinuxAppImage,
                                    QStringLiteral("/home/me/Apps/KetupaView.AppImage"), false};
    ok &= check(stagingPath(appImage, Version{1, 2, 0}) ==
                    QStringLiteral("/home/me/Apps/.KetupaView-1.2.0-Linux-x86_64.AppImage.part"),
                "AppImage is staged beside the running file");
    return ok;
}

bool testInstallerArguments()
{
    bool ok = true;
    const InstalledPackage perUser{PackageKind::WindowsInstaller, QStringLiteral("C:/x"), false};
    const InstalledPackage allUsers{PackageKind::WindowsInstaller, QStringLiteral("C:/x"), true};
    const QStringList silent = windowsInstallerArguments(perUser, true,
                                                         QStringLiteral("C:/x/ketupaview.exe"),
                                                         QStringLiteral("C:/t/u.log"));
    ok &= check(silent.contains(QStringLiteral("/SILENT")) &&
                    silent.contains(QStringLiteral("/SUPPRESSMSGBOXES")),
                "update runs the installer silently");
    ok &= check(silent.contains(QStringLiteral("/CURRENTUSER")) &&
                    !silent.contains(QStringLiteral("/ALLUSERS")),
                "per-user installation stays per-user");
    ok &= check(silent.contains(QStringLiteral("/KETUPAVIEWUPDATE=1")),
                "installer waits for this process");
    ok &= check(silent.contains(QStringLiteral("/KETUPAVIEWRELAUNCH=") +
                                QDir::toNativeSeparators(QStringLiteral("C:/x/ketupaview.exe"))),
                "installer restarts KetupaView");
    const QStringList wizard = windowsInstallerArguments(allUsers, false, QStringLiteral("a"),
                                                         QStringLiteral("b"));
    ok &= check(!wizard.contains(QStringLiteral("/SILENT")) &&
                    wizard.contains(QStringLiteral("/ALLUSERS")),
                "retry shows the wizard and keeps the all-users scope");
    return ok;
}

bool testAppImageHelpers()
{
    bool ok = true;
    ok &= check(versionOutputMatches("KetupaView 1.2.0\n", Version{1, 2, 0}),
                "--version output is recognised");
    ok &= check(!versionOutputMatches("KetupaView 1.2.1\n", Version{1, 2, 0}),
                "another version is refused");
    ok &= check(!versionOutputMatches("Something 1.2.0\n", Version{1, 2, 0}),
                "another program is refused");

    QProcessEnvironment current;
    current.insert(QStringLiteral("APPDIR"), QStringLiteral("/tmp/.mount_Ketu123"));
    current.insert(QStringLiteral("APPIMAGE"), QStringLiteral("/home/me/K.AppImage"));
    current.insert(QStringLiteral("PATH"),
                   QStringLiteral("/tmp/.mount_Ketu123/usr/bin:/usr/bin:/bin"));
    current.insert(QStringLiteral("QT_PLUGIN_PATH"), QStringLiteral("/tmp/.mount_Ketu123/usr/plugins"));
    current.insert(QStringLiteral("HOME"), QStringLiteral("/home/me"));
    current.insert(QStringLiteral("OTHER"), QStringLiteral("/tmp/.mount_Ketu1234/x"));
    const QProcessEnvironment child = appImageChildEnvironment(current);
    ok &= check(!child.contains(QStringLiteral("APPDIR")) && !child.contains(QStringLiteral("APPIMAGE")),
                "AppImage runtime variables are dropped");
    ok &= check(child.value(QStringLiteral("PATH")) == QStringLiteral("/usr/bin:/bin"),
                "mount entries are removed from search paths");
    ok &= check(!child.contains(QStringLiteral("QT_PLUGIN_PATH")),
                "a variable naming only the mount is dropped");
    ok &= check(child.value(QStringLiteral("HOME")) == QStringLiteral("/home/me") &&
                    child.value(QStringLiteral("OTHER")) == QStringLiteral("/tmp/.mount_Ketu1234/x"),
                "unrelated variables are kept");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    bool ok = true;
    ok &= testVersions();
    ok &= testPackageNames();
    ok &= testFlatpak();
    ok &= testReleaseParsing();
    ok &= testChecksums();
    ok &= testMarkerAndPaths();
    ok &= testInstallerArguments();
    ok &= testAppImageHelpers();
    return ok ? 0 : 1;
}
