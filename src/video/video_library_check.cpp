#include "video_library_check.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTextStream>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

#if defined(KETUPAVIEW_HAS_MPV)
#include "mpv_library.h"

#include <clocale>
#endif

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(Q_OS_LINUX)
#include <link.h>
#endif

#if defined(KETUPAVIEW_HAS_MPV) && !defined(Q_OS_WIN)
// Q_INIT_RESOURCE must be used outside of any namespace.
static void initVideoLibraryCheckResources()
{
    Q_INIT_RESOURCE(video_library_check);
}
#endif

namespace ketupaview::ui {
namespace {

constexpr char Option[] = "--video-library-check";

void print(const QString &line)
{
    QTextStream(stdout) << "video-library-check: " << line << Qt::endl;
}

int fail(VideoLibraryCheckResult result, const QString &message)
{
    QTextStream(stderr) << "video-library-check: FAIL: " << message << Qt::endl;
    return static_cast<int>(result);
}

#if defined(Q_OS_WIN)
// ketupaview.exe is a GUI program; give the check the caller's console when
// its output is not already redirected to a file or pipe.
void attachParentConsole()
{
    const HANDLE output = ::GetStdHandle(STD_OUTPUT_HANDLE);
    if ((output == nullptr || output == INVALID_HANDLE_VALUE) &&
        ::AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE *ignored = nullptr;
        freopen_s(&ignored, "CONOUT$", "w", stdout);
        freopen_s(&ignored, "CONOUT$", "w", stderr);
    }
}
#endif

#if defined(KETUPAVIEW_HAS_MPV)

// Every shared library mapped into this process, by absolute path.
QSet<QString> loadedModules()
{
    QSet<QString> modules;
#if defined(Q_OS_WIN)
    HMODULE handles[2048];
    DWORD needed = 0;
    if (::K32EnumProcessModules(::GetCurrentProcess(), handles, sizeof(handles), &needed)) {
        const DWORD count = std::min<DWORD>(needed / sizeof(HMODULE), DWORD(std::size(handles)));
        for (DWORD index = 0; index < count; ++index) {
            wchar_t path[32768];
            const DWORD length = ::GetModuleFileNameW(handles[index], path, DWORD(std::size(path)));
            if (length > 0 && length < std::size(path)) {
                modules.insert(QDir::cleanPath(QString::fromWCharArray(path, int(length))));
            }
        }
    }
#elif defined(Q_OS_LINUX)
    dl_iterate_phdr(
        [](dl_phdr_info *info, size_t, void *data) {
            if (info->dlpi_name != nullptr && info->dlpi_name[0] != '\0') {
                static_cast<QSet<QString> *>(data)->insert(QDir::cleanPath(
                    QFileInfo(QString::fromLocal8Bit(info->dlpi_name)).absoluteFilePath()));
            }
            return 0;
        },
        &modules);
#endif
    return modules;
}

#if !defined(Q_OS_WIN)
struct HostLibraryRule final {
    QRegularExpression pattern;
    bool hostOnly = false;
};

// packaging/linux/external-libraries.txt, compiled in as a resource.
QList<HostLibraryRule> hostLibraryRules()
{
    initVideoLibraryCheckResources();
    QList<HostLibraryRule> rules;
    QFile file(QStringLiteral(":/video-library-check/external-libraries.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return rules;
    }
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QStringList fields = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (fields.size() != 2) {
            continue;
        }
        // host-only and not-needed libraries must both come from the host.
        rules.append({QRegularExpression::fromWildcard(fields.at(1), Qt::CaseSensitive),
                      fields.at(0) != QStringLiteral("host")});
    }
    return rules;
}
#endif

// Checks where libmpv and everything it brought in were loaded from. Returns
// the problems found; prints every new library in strict mode for the log.
QStringList checkModuleOrigins(const QSet<QString> &before, bool strict)
{
    QStringList problems;
    QStringList added(loadedModules().subtract(before).values());
    added.sort();
    const QString applicationDirectory =
        QDir::cleanPath(QCoreApplication::applicationDirPath());
#if defined(Q_OS_WIN)
    wchar_t windowsPath[MAX_PATH];
    const UINT length = ::GetSystemWindowsDirectoryW(windowsPath, MAX_PATH);
    const QString windowsDirectory =
        QDir::cleanPath(QString::fromWCharArray(windowsPath, int(length))) + QLatin1Char('/');
    for (const QString &module : added) {
        const QString directory = QFileInfo(module).absolutePath();
        QString origin;
        if (directory.compare(applicationDirectory, Qt::CaseInsensitive) == 0) {
            origin = QStringLiteral("package");
        } else if (module.startsWith(windowsDirectory, Qt::CaseInsensitive)) {
            origin = QStringLiteral("system");
        } else {
            origin = QStringLiteral("OUTSIDE PACKAGE");
            problems.append(module);
        }
        if (strict) {
            print(QStringLiteral("  loaded [%1] %2").arg(origin, module));
        }
    }
#else
    const QString bundleDirectory =
        QDir::cleanPath(applicationDirectory + QStringLiteral("/../lib")) + QLatin1Char('/');
    const QList<HostLibraryRule> rules = hostLibraryRules();
    if (rules.isEmpty()) {
        problems.append(QStringLiteral("the embedded host-library list is missing"));
    }
    for (const QString &module : added) {
        const QString name = QFileInfo(module).fileName();
        const HostLibraryRule *rule = nullptr;
        for (const HostLibraryRule &candidate : rules) {
            if (candidate.pattern.match(name).hasMatch()) {
                rule = &candidate;
                break;
            }
        }
        const bool bundled = module.startsWith(bundleDirectory) ||
                             QFileInfo(module).absolutePath() == applicationDirectory;
        QString origin;
        if (bundled && rule != nullptr && rule->hostOnly) {
            origin = QStringLiteral("BUNDLED DRIVER LIBRARY");
            problems.append(module + QStringLiteral(" (graphics driver libraries must not be bundled)"));
        } else if (bundled) {
            origin = QStringLiteral("package");
        } else if (rule != nullptr) {
            origin = QStringLiteral("host");
        } else {
            origin = QStringLiteral("OUTSIDE PACKAGE");
            problems.append(module);
        }
        if (strict) {
            print(QStringLiteral("  loaded [%1] %2").arg(origin, module));
        }
    }
#endif
    if (!strict) {
        print(QStringLiteral("libmpv brought in %1 more libraries").arg(added.size()));
        return {};
    }
    return problems;
}

QString takeString(char *value)
{
    if (value == nullptr) {
        return {};
    }
    QString result = QString::fromUtf8(value);
    mpv().free(value);
    return result;
}

QString property(mpv_handle *handle, const char *name)
{
    return takeString(mpv().getPropertyString(handle, name));
}

void setOption(mpv_handle *handle, const char *name, const char *value)
{
    // Options that this libmpv version does not know are not fatal; the check
    // only needs the output and decoding options, verified below.
    if (mpv().setOptionString(handle, name, value) < 0) {
        print(QStringLiteral("note: option %1=%2 not accepted").arg(
            QString::fromLatin1(name), QString::fromLatin1(value)));
    }
}

struct DecodeOutcome final {
    VideoLibraryCheckResult result = VideoLibraryCheckResult::DecodeFailed;
    QString message;
};

// Encoders mpv itself uses for screenshots (PNG, JPEG, WebP, JPEG XL).
// Everything else is unnecessary in a player and, for H.264/HEVC encoders
// such as x264/x265, a licensing and patent burden.
bool isScreenshotEncoder(const QString &driver)
{
    static const QStringList allowed{QStringLiteral("png"), QStringLiteral("mjpeg"),
                                     QStringLiteral("libwebp"),
                                     QStringLiteral("libwebp_anim"),
                                     QStringLiteral("libjxl")};
    return allowed.contains(driver);
}

// The libavcodec encoders compiled into this libmpv build that mpv does not
// need for screenshots.
QStringList unnecessaryEncoders(mpv_handle *handle)
{
    QStringList encoders;
    const int count = property(handle, "encoder-list/count").toInt();
    for (int index = 0; index < count; ++index) {
        const QByteArray name = "encoder-list/" + QByteArray::number(index) + "/driver";
        const QString driver = property(handle, name.constData());
        if (!driver.isEmpty() && !isScreenshotEncoder(driver)) {
            encoders.append(driver);
        }
    }
    encoders.removeDuplicates();
    return encoders;
}

DecodeOutcome decodeFile(const QString &path, int timeoutSeconds, bool requireDecoderOnly)
{
    // libmpv refuses to start unless numbers are formatted the "C" way.
    std::setlocale(LC_NUMERIC, "C");
    mpv_handle *handle = mpv().create();
    if (handle == nullptr) {
        return {VideoLibraryCheckResult::PlayerFailed, QStringLiteral("mpv_create failed")};
    }
    struct Destroy {
        mpv_handle *handle;
        ~Destroy() { mpv().terminateDestroy(handle); }
    } destroy{handle};

    // A self-contained, headless player: no user configuration, scripts,
    // network helpers or input; null outputs; software decoding, so that a
    // missing FFmpeg decoder cannot hide behind a hardware decoder; untimed,
    // so the clip is decoded as fast as possible; and kept open at the end,
    // so the number of the last decoded frame can still be read there.
    for (const auto &[name, value] : {
             std::pair{"config", "no"}, std::pair{"terminal", "no"},
             std::pair{"load-scripts", "no"}, std::pair{"ytdl", "no"},
             std::pair{"osc", "no"}, std::pair{"input-default-bindings", "no"},
             std::pair{"input-vo-keyboard", "no"}, std::pair{"load-auto-profiles", "no"},
             std::pair{"resume-playback", "no"}, std::pair{"save-position-on-quit", "no"},
             std::pair{"vo", "null"}, std::pair{"ao", "null"}, std::pair{"hwdec", "no"},
             std::pair{"untimed", "yes"}, std::pair{"idle", "yes"},
             std::pair{"keep-open", "yes"}}) {
        setOption(handle, name, value);
    }
    mpv().requestLogMessages(handle, "warn");
    if (mpv().initialize(handle) < 0) {
        return {VideoLibraryCheckResult::PlayerFailed, QStringLiteral("mpv_initialize failed")};
    }
    print(QStringLiteral("mpv %1, FFmpeg %2")
              .arg(property(handle, "mpv-version"), property(handle, "ffmpeg-version")));
    const QStringList encoders = unnecessaryEncoders(handle);
    print(QStringLiteral("encoders beyond screenshots: %1%2")
              .arg(encoders.size())
              .arg(encoders.isEmpty() ? QString()
                                      : QStringLiteral(" (") +
                                            QStringList(encoders.mid(0, 12)).join(
                                                QStringLiteral(", ")) +
                                            (encoders.size() > 12 ? QStringLiteral(", ...)")
                                                                  : QStringLiteral(")"))));
    if (requireDecoderOnly && !encoders.isEmpty()) {
        return {VideoLibraryCheckResult::EncodersPresent,
                QStringLiteral("this libmpv build contains %1 encoders, but release inputs must "
                               "be decoder-only builds: %2")
                    .arg(encoders.size())
                    .arg(QStringList(encoders.mid(0, 20)).join(QStringLiteral(", ")) +
                         (encoders.size() > 20 ? QStringLiteral(", ...") : QString()))};
    }
    mpv().observeProperty(handle, 1, "eof-reached", MPV_FORMAT_FLAG);

    const QByteArray file = path.toUtf8();
    const char *command[] = {"loadfile", file.constData(), nullptr};
    if (mpv().commandAsync(handle, 0, command) < 0) {
        return {VideoLibraryCheckResult::DecodeFailed, QStringLiteral("loadfile was refused")};
    }

    QStringList log;
    bool loaded = false;
    bool hasVideo = false;
    bool hasAudio = false;
    bool videoDecoded = false;
    bool audioDecoded = false;
    const auto failure = [&log](const QString &reason) {
        QString message = reason;
        if (!log.isEmpty()) {
            message += QStringLiteral("\n  mpv log:\n    ") + log.join(QStringLiteral("\n    "));
        }
        return DecodeOutcome{VideoLibraryCheckResult::DecodeFailed, message};
    };
    // Called once playback has reached the end of the file.
    const auto evaluate = [&]() -> DecodeOutcome {
        if (!hasVideo) {
            return failure(QStringLiteral("the file has no video track"));
        }
        if (!videoDecoded) {
            return failure(QStringLiteral(
                "no video frame was decoded (is the FFmpeg decoder missing?)"));
        }
        if (hasAudio && !audioDecoded) {
            return failure(QStringLiteral(
                "the audio track was not decoded (is the FFmpeg decoder missing?)"));
        }
        // Frame numbers start at 0; the container's estimate, when known,
        // tells whether decoding really went through the whole stream.
        const qint64 frames = property(handle, "estimated-frame-number").toLongLong() + 1;
        const qint64 expected = property(handle, "estimated-frame-count").toLongLong();
        if (frames < 2 || (expected > 0 && frames * 10 < expected * 9)) {
            return failure(QStringLiteral("only %1 of about %2 video frames were decoded")
                               .arg(frames).arg(expected));
        }
        print(QStringLiteral("decoded to the end: %1 of %2 video frames%3")
                  .arg(frames)
                  .arg(expected)
                  .arg(hasAudio ? QStringLiteral(", audio decoded") : QString()));
        return {VideoLibraryCheckResult::Passed, {}};
    };
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < qint64(timeoutSeconds) * 1000) {
        const mpv_event *event = mpv().waitEvent(handle, 0.25);
        switch (event->event_id) {
        case MPV_EVENT_LOG_MESSAGE: {
            const auto *message = static_cast<const mpv_event_log_message *>(event->data);
            if (log.size() < 40) {
                log.append(QStringLiteral("[%1] %2").arg(
                    QString::fromUtf8(message->prefix),
                    QString::fromUtf8(message->text).trimmed()));
            }
            break;
        }
        case MPV_EVENT_FILE_LOADED: {
            loaded = true;
            const int count = property(handle, "track-list/count").toInt();
            for (int index = 0; index < count; ++index) {
                const QByteArray name = "track-list/" + QByteArray::number(index) + "/type";
                const QString type = property(handle, name.constData());
                hasVideo |= type == QStringLiteral("video");
                hasAudio |= type == QStringLiteral("audio");
            }
            print(QStringLiteral("opened: %1 track(s), video codec \"%2\", audio codec \"%3\"")
                      .arg(count)
                      .arg(property(handle, "current-tracks/video/codec"),
                           property(handle, "current-tracks/audio/codec")));
            break;
        }
        case MPV_EVENT_VIDEO_RECONFIG:
            videoDecoded |= !property(handle, "video-out-params/pixelformat").isEmpty();
            break;
        case MPV_EVENT_AUDIO_RECONFIG:
            audioDecoded |= !property(handle, "audio-out-params/format").isEmpty();
            break;
        case MPV_EVENT_PROPERTY_CHANGE: {
            const auto *change = static_cast<const mpv_event_property *>(event->data);
            if (loaded && change->format == MPV_FORMAT_FLAG &&
                *static_cast<const int *>(change->data) != 0) {
                return evaluate();
            }
            break;
        }
        case MPV_EVENT_END_FILE: {
            const auto *end = static_cast<const mpv_event_end_file *>(event->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                return failure(QStringLiteral("mpv could not play the file: %1").arg(
                    QString::fromUtf8(mpv().errorString(end->error))));
            }
            // keep-open holds the file at its end, so any end is premature.
            return failure(QStringLiteral("playback ended before the end of the file"));
        }
        default:
            break;
        }
    }
    return {VideoLibraryCheckResult::TimedOut,
            QStringLiteral("decoding did not finish within %1 seconds").arg(timeoutSeconds)};
}

#endif // KETUPAVIEW_HAS_MPV

} // namespace

bool isVideoLibraryCheckRequested(int argc, char **argv)
{
    return argc >= 2 && std::strcmp(argv[1], Option) == 0;
}

int runVideoLibraryCheck(int argc, char **argv)
{
#if defined(Q_OS_WIN)
    attachParentConsole();
#endif
    QCoreApplication application(argc, argv);
    const QStringList arguments = application.arguments();
    const QString usage = QStringLiteral(
        "usage: ketupaview --video-library-check <video-file> [--require-bundled-mpv] "
        "[--require-decoder-only] [--timeout-seconds <1-600>]");
    QString file;
    bool requireBundled = false;
    bool requireDecoderOnly = false;
    int timeoutSeconds = 30;
    for (qsizetype index = 2; index < arguments.size(); ++index) {
        const QString &argument = arguments.at(index);
        if (argument == QStringLiteral("--require-bundled-mpv")) {
            requireBundled = true;
        } else if (argument == QStringLiteral("--require-decoder-only")) {
            requireDecoderOnly = true;
        } else if (argument == QStringLiteral("--timeout-seconds") &&
                   index + 1 < arguments.size()) {
            bool valid = false;
            timeoutSeconds = arguments.at(++index).toInt(&valid);
            if (!valid || timeoutSeconds < 1 || timeoutSeconds > 600) {
                return fail(VideoLibraryCheckResult::UsageError, usage);
            }
        } else if (!argument.startsWith(QStringLiteral("--")) && file.isEmpty()) {
            file = argument;
        } else {
            return fail(VideoLibraryCheckResult::UsageError, usage);
        }
    }
    const QFileInfo fileInfo(file);
    if (file.isEmpty()) {
        return fail(VideoLibraryCheckResult::UsageError, usage);
    }
    if (!fileInfo.isFile() || !fileInfo.isReadable()) {
        return fail(VideoLibraryCheckResult::UsageError,
                    QStringLiteral("not a readable local file: %1").arg(file));
    }

#if !defined(KETUPAVIEW_HAS_MPV)
    Q_UNUSED(requireBundled);
    Q_UNUSED(requireDecoderOnly);
    Q_UNUSED(timeoutSeconds);
    return fail(VideoLibraryCheckResult::BuiltWithoutVideo,
                QStringLiteral("this KetupaView was built without libmpv, so it cannot play "
                               "video (configure with -DKETUPAVIEW_ENABLE_MPV=ON "
                               "-DKETUPAVIEW_REQUIRE_MPV=ON)"));
#else
    const MpvLibrarySearch search =
        requireBundled ? MpvLibrarySearch::BundledOnly : MpvLibrarySearch::Default;
    print(QStringLiteral("looking for libmpv%1: %2")
              .arg(requireBundled ? QStringLiteral(" (bundled copy only)") : QString(),
                   mpvLibraryCandidates(search).join(QStringLiteral(", "))));
    const QSet<QString> modulesBefore = loadedModules();
    if (loadMpvLibrary(nullptr, search) == nullptr) {
        const QString details = mpvLibraryLoadDetails();
        switch (mpvLibraryStatus()) {
        case MpvLibraryStatus::Incompatible:
            return fail(VideoLibraryCheckResult::LibraryIncompatible,
                        QStringLiteral("libmpv is not compatible: %1").arg(details));
        case MpvLibraryStatus::NotLoadable:
            return fail(VideoLibraryCheckResult::LibraryNotLoadable,
                        QStringLiteral("libmpv exists but could not be loaded; a library it "
                                       "needs is probably missing: %1").arg(details));
        default:
            return fail(VideoLibraryCheckResult::LibraryNotFound,
                        QStringLiteral("libmpv was not found: %1").arg(details));
        }
    }
    const QString libraryPath = mpvLibraryFilePath();
    const unsigned long api = mpv().clientApiVersion();
    print(QStringLiteral("loaded %1 (client API %2.%3, built against %4.%5)")
              .arg(libraryPath)
              .arg(api >> 16).arg(api & 0xffff)
              .arg(MPV_CLIENT_API_VERSION >> 16).arg(MPV_CLIENT_API_VERSION & 0xffff));
    if (requireBundled) {
        const QString expected = QDir::cleanPath(mpvLibraryCandidates(search).constFirst());
        if (libraryPath.compare(expected, Qt::CaseInsensitive) != 0) {
            return fail(VideoLibraryCheckResult::LoadedOutsideBundle,
                        QStringLiteral("libmpv was loaded from %1, expected the bundled %2")
                            .arg(libraryPath.isEmpty() ? QStringLiteral("an unknown location")
                                                       : libraryPath,
                                 expected));
        }
    }

    const DecodeOutcome outcome = decodeFile(fileInfo.absoluteFilePath(), timeoutSeconds, requireDecoderOnly);
    // After decoding, so libraries the decoders open late are included.
    const QStringList outside = checkModuleOrigins(modulesBefore, requireBundled);
    if (!outside.isEmpty()) {
        return fail(VideoLibraryCheckResult::LoadedOutsideBundle,
                    QStringLiteral("libraries were loaded from outside the package:\n  %1")
                        .arg(outside.join(QStringLiteral("\n  "))));
    }
    if (outcome.result != VideoLibraryCheckResult::Passed) {
        return fail(outcome.result, outcome.message);
    }
    print(QStringLiteral("PASS"));
    return 0;
#endif
}

} // namespace ketupaview::ui
