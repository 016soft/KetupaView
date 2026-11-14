#include "video_module_loader.h"

#include <ketupaview/core/log_categories.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QRegularExpression>

#include <map>

#ifndef KETUPAVIEW_VIDEO_MODULE_NAME
#define KETUPAVIEW_VIDEO_MODULE_NAME "ketupaview_video"
#endif
#ifndef KETUPAVIEW_VIDEO_MODULE_LIBDIR
#define KETUPAVIEW_VIDEO_MODULE_LIBDIR "lib"
#endif

namespace ketupaview::ui {
namespace {

// Debian/Ubuntu packages that provide the libraries Qt Multimedia needs from
// the host. Other systems get the library name only.
const std::map<QString, QString> &debianPackages()
{
    static const std::map<QString, QString> packages{
        {QStringLiteral("libOpenGL.so.0"), QStringLiteral("libopengl0")},
        {QStringLiteral("libGLX.so.0"), QStringLiteral("libglx0")},
        {QStringLiteral("libEGL.so.1"), QStringLiteral("libegl1")},
        {QStringLiteral("libGL.so.1"), QStringLiteral("libgl1")},
        {QStringLiteral("libpulse.so.0"), QStringLiteral("libpulse0")},
    };
    return packages;
}

VideoModule load()
{
    VideoModule module;
    QStringList attempts;
    bool found = false;
    for (const QString &candidate : videoModuleCandidates()) {
        if (!QFileInfo::exists(candidate)) {
            attempts.append(candidate + QStringLiteral(": not found"));
            continue;
        }
        found = true;
        QLibrary library(candidate);
        if (!library.load()) {
            attempts.append(candidate + QStringLiteral(": ") + library.errorString());
            module.userMessage = videoModuleLoadMessage(library.errorString(), true);
            break;
        }
        auto factory = reinterpret_cast<VideoPlayerFactory>(
            library.resolve(VideoPlayerFactorySymbol));
        if (factory == nullptr) {
            attempts.append(candidate + QStringLiteral(": no ") +
                            QLatin1StringView(VideoPlayerFactorySymbol));
            module.userMessage = videoModuleLoadMessage(library.errorString(), true);
            break;
        }
        // The library stays loaded for the rest of the process.
        module.factory = factory;
        qCInfo(lcKetupaVideo).noquote() << "Video module loaded:" << candidate;
        return module;
    }
    if (!found) {
        module.userMessage = videoModuleLoadMessage({}, false);
    }
    module.technicalDetail = attempts.join(QStringLiteral("; "));
    qCWarning(lcKetupaVideo).noquote() << "Video module unavailable:" << module.technicalDetail;
    return module;
}

} // namespace

QStringList videoModuleCandidates()
{
    return videoModuleCandidatesFor(QCoreApplication::applicationFilePath());
}

QStringList videoModuleCandidatesFor(const QString &executableFilePath)
{
    const QString name = QStringLiteral(KETUPAVIEW_VIDEO_MODULE_NAME);
    // Qt keeps an absolute argv[0] as the application path without resolving
    // symbolic links, and linuxdeploy's AppRun starts the application through
    // AppRun.wrapped -> usr/bin/ketupaview in the AppDir root. The module is
    // installed relative to the real executable.
    const QFileInfo executable(executableFilePath);
    const QString canonicalDirectory = executable.canonicalPath();
    const QDir applicationDirectory(canonicalDirectory.isEmpty() ? executable.absolutePath()
                                                                 : canonicalDirectory);
    QStringList candidates{applicationDirectory.filePath(name)};
#ifndef Q_OS_WIN
    for (const QString &libraryDirectory :
         {QStringLiteral(KETUPAVIEW_VIDEO_MODULE_LIBDIR), QStringLiteral("lib")}) {
        const QString path = QDir::cleanPath(
            applicationDirectory.filePath(QStringLiteral("../") + libraryDirectory + u'/' + name));
        if (!candidates.contains(path)) {
            candidates.append(path);
        }
    }
#endif
    return candidates;
}

QString videoModuleLoadMessage(const QString &loaderError, bool moduleFound)
{
    if (!moduleFound) {
        return QCoreApplication::translate(
            "VideoModuleLoader",
            "This KetupaView installation is missing its video playback module. Reinstall "
            "KetupaView to play videos. Images and archives are not affected.");
    }
    // glibc's loader names the first library it could not find.
    static const QRegularExpression missingLibrary(
        QStringLiteral(R"(([A-Za-z0-9_.+-]+\.so(?:\.[0-9]+)*): cannot open shared object file)"));
    const QRegularExpressionMatch match = missingLibrary.match(loaderError);
    if (match.hasMatch()) {
        const QString library = match.captured(1);
        const auto package = debianPackages().find(library);
        if (package != debianPackages().end()) {
            return QCoreApplication::translate(
                       "VideoModuleLoader",
                       "Video playback needs the system library %1, which is not installed. On "
                       "Ubuntu or Debian, install it with: sudo apt install %2. Images and "
                       "archives are not affected.")
                .arg(library, package->second);
        }
        return QCoreApplication::translate(
                   "VideoModuleLoader",
                   "Video playback needs the system library %1, which is not installed. Install "
                   "it with your system's package manager. Images and archives are not "
                   "affected.")
            .arg(library);
    }
    return QCoreApplication::translate(
        "VideoModuleLoader",
        "The video playback module could not be loaded, so videos cannot be played. Images and "
        "archives are not affected. Details are in KetupaView.log in KetupaView's settings "
        "folder.");
}

const VideoModule &videoModule()
{
    static const VideoModule module = load();
    return module;
}

} // namespace ketupaview::ui
