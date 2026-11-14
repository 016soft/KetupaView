// Tests for the video module loader: the messages shown when the module
// cannot be loaded (a missing host OpenGL library on Ubuntu 18.04 must name
// the package to install), where the module is looked for, and loading the
// real module from the build directory.
#include "video/video_module_loader.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>
#include <memory>

using namespace ketupaview::ui;

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

bool messages()
{
    const QString glibcError = QStringLiteral(
        "Cannot load library /tmp/.mount_x/usr/lib/ketupaview_video.so: (libOpenGL.so.0: "
        "cannot open shared object file: No such file or directory)");
    const QString openGl = videoModuleLoadMessage(glibcError, true);
    bool ok = check(openGl.contains(QStringLiteral("libOpenGL.so.0")) &&
                        openGl.contains(QStringLiteral("sudo apt install libopengl0")),
                    "a missing libOpenGL.so.0 names the library and the Debian package");
    ok &= check(openGl.contains(QStringLiteral("Images and archives are not affected")),
                "the message says images still work");
    ok &= check(!openGl.contains(QStringLiteral("/tmp/.mount_x")),
                "the message does not show the system loader's path");
    const QString other = videoModuleLoadMessage(
        QStringLiteral("libfoo.so.3: cannot open shared object file: No such file or directory"),
        true);
    ok &= check(other.contains(QStringLiteral("libfoo.so.3")) &&
                    other.contains(QStringLiteral("package manager")) &&
                    !other.contains(QStringLiteral("apt install")),
                "an unknown missing library is named without a guessed package");
    ok &= check(videoModuleLoadMessage({}, false).contains(QStringLiteral("missing its video")),
                "a missing module asks for a reinstall");
    ok &= check(videoModuleLoadMessage(QStringLiteral("The specified module could not be found."),
                                       true)
                    .contains(QStringLiteral("KetupaView.log")),
                "other failures point to the log");
    return ok;
}

// linuxdeploy's AppRun starts usr/bin/ketupaview through the symbolic link
// AppRun.wrapped in the AppDir root, and Qt reports the link as the
// application path. The module must still be found next to the real executable.
bool candidatesThroughLauncherLink()
{
#ifdef Q_OS_WIN
    return true;
#else
    QTemporaryDir appDir;
    const QDir root(QDir(appDir.path()).canonicalPath());
    bool ok = check(appDir.isValid() && root.mkpath(QStringLiteral("usr/bin")),
                    "a temporary AppDir layout is created");
    const QString executable = root.filePath(QStringLiteral("usr/bin/ketupaview"));
    QFile file(executable);
    ok &= check(file.open(QIODevice::WriteOnly), "the stand-in executable is created");
    file.close();
    const QString link = root.filePath(QStringLiteral("AppRun.wrapped"));
    ok &= check(QFile::link(QStringLiteral("usr/bin/ketupaview"), link),
                "the launcher link is created");
    const QStringList candidates = videoModuleCandidatesFor(link);
    ok &= check(candidates == videoModuleCandidatesFor(executable),
                "a launcher link gives the same locations as the executable itself");
    ok &= check(!candidates.isEmpty() &&
                    candidates.first().startsWith(root.filePath(QStringLiteral("usr/bin/"))),
                "the module is looked for beside the real executable, not beside the link");
    bool inLibraryDirectory = false;
    for (const QString &candidate : candidates) {
        inLibraryDirectory |= candidate.startsWith(root.filePath(QStringLiteral("usr/lib")));
    }
    ok &= check(inLibraryDirectory, "and in the AppDir's usr/lib");
    return ok;
#endif
}

bool candidatesAndRealModule()
{
    const QStringList candidates = videoModuleCandidates();
    const QDir applicationDirectory(
        QFileInfo(QCoreApplication::applicationFilePath()).canonicalPath());
    bool ok = check(!candidates.isEmpty() &&
                        candidates.first().startsWith(applicationDirectory.path()) &&
                        candidates.first().contains(QStringLiteral("ketupaview_video")),
                    "the module is looked for beside the executable first");
#ifndef Q_OS_WIN
    ok &= check(candidates.size() >= 2 && candidates.at(1).contains(QStringLiteral("/lib")),
                "then in the library directory next to it (AppImage, installs)");
#endif
    // The test runs from the build directory, where the module is built.
    const VideoModule &module = videoModule();
    ok &= check(module.factory != nullptr, "the built video module loads and exports its factory");
    if (module.factory != nullptr) {
        VideoPlayerCallbacks callbacks;
        ok &= check(module.factory(VideoPlayerInterfaceVersion + 1, &callbacks) == nullptr,
                    "a different interface version is refused");
        std::unique_ptr<VideoPlayer> player(module.factory(VideoPlayerInterfaceVersion, &callbacks));
        ok &= check(player != nullptr && player->videoSize().isEmpty(),
                    "the module creates a player");
    } else {
        std::cout << "  load detail: " << module.technicalDetail.toStdString() << '\n';
    }
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = messages();
    ok &= candidatesThroughLauncherLink();
    ok &= candidatesAndRealModule();
    std::cout << (ok ? "ALL PASSED" : "FAILURES") << '\n';
    return ok ? 0 : 1;
}
