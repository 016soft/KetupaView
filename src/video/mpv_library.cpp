#include "mpv_library.h"

#include <ketupaview/core/log_categories.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>

#include <memory>
#include <type_traits>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace ketupaview::ui {
namespace {

struct LoadedLibrary final {
    std::unique_ptr<QLibrary> library;
    MpvApi api{};
    QString error;
    QString details;
    MpvLibraryStatus status = MpvLibraryStatus::NotAttempted;
    bool attempted = false;
    bool loaded = false;
};

LoadedLibrary &state()
{
    static LoadedLibrary loaded;
    return loaded;
}

// Resolves every function; false (naming the first missing one) when the
// library is not a compatible libmpv.
bool resolve(QLibrary &library, MpvApi &api, QString &missing)
{
    const auto get = [&library, &missing](auto &pointer, const char *name) {
        pointer = reinterpret_cast<std::remove_reference_t<decltype(pointer)>>(
            library.resolve(name));
        if (pointer == nullptr && missing.isEmpty()) {
            missing = QString::fromLatin1(name);
        }
    };
    get(api.clientApiVersion, "mpv_client_api_version");
    get(api.create, "mpv_create");
    get(api.initialize, "mpv_initialize");
    get(api.terminateDestroy, "mpv_terminate_destroy");
    get(api.setOptionString, "mpv_set_option_string");
    get(api.setPropertyString, "mpv_set_property_string");
    get(api.getPropertyString, "mpv_get_property_string");
    get(api.observeProperty, "mpv_observe_property");
    get(api.commandAsync, "mpv_command_async");
    get(api.waitEvent, "mpv_wait_event");
    get(api.setWakeupCallback, "mpv_set_wakeup_callback");
    get(api.requestLogMessages, "mpv_request_log_messages");
    get(api.errorString, "mpv_error_string");
    get(api.free, "mpv_free");
    get(api.renderContextCreate, "mpv_render_context_create");
    get(api.renderContextFree, "mpv_render_context_free");
    get(api.renderContextRender, "mpv_render_context_render");
    get(api.renderContextSetUpdateCallback, "mpv_render_context_set_update_callback");
    get(api.streamCbAddRo, "mpv_stream_cb_add_ro");
    return missing.isEmpty();
}

} // namespace

QStringList mpvLibraryCandidates(MpvLibrarySearch search)
{
    const QDir applicationDirectory(QCoreApplication::applicationDirPath());
    const QString name = QStringLiteral(KETUPAVIEW_MPV_LIBRARY_NAME);
#if defined(Q_OS_WIN)
    Q_UNUSED(search);
    return {applicationDirectory.filePath(name)};
#else
    // A bundled copy (AppImage: usr/bin/../lib) first, then the system one.
    const QString bundled =
        QDir::cleanPath(applicationDirectory.filePath(QStringLiteral("../lib/") + name));
    if (search == MpvLibrarySearch::BundledOnly) {
        return {bundled};
    }
    return {bundled, applicationDirectory.filePath(name), name};
#endif
}

QString mpvLibraryErrorText(MpvLibraryStatus status)
{
    // The loader's own explanation (often a missing dependency or symbol
    // version) is in the log; the message says where to find it.
    const QString seeLog = QCoreApplication::translate(
        "MpvLibrary", "Details are in KetupaView.log in KetupaView's settings folder.");
    switch (status) {
    case MpvLibraryStatus::Incompatible:
        return QCoreApplication::translate(
                   "MpvLibrary", "The installed video player library (libmpv) is not compatible.") +
               QLatin1Char(' ') + seeLog;
    case MpvLibraryStatus::NotFound:
#if !defined(Q_OS_WIN)
        return QCoreApplication::translate(
                   "MpvLibrary",
                   "Videos cannot be played because libmpv.so.2 was not found. Install your "
                   "distribution's mpv library package (for example libmpv2 or mpv).") +
               QLatin1Char(' ') + seeLog;
#endif
    case MpvLibraryStatus::NotLoadable:
    default:
        return QCoreApplication::translate(
                   "MpvLibrary",
                   "The video player library could not be loaded, so videos cannot be played. "
                   "It may be missing, or a library it needs (such as the graphics driver's "
                   "Vulkan or OpenGL support) may not be installed or may be incompatible.") +
               QLatin1Char(' ') + seeLog;
    }
}

const MpvApi *loadMpvLibrary(QString *errorMessage, MpvLibrarySearch search)
{
    LoadedLibrary &loaded = state();
    if (!loaded.attempted) {
        loaded.attempted = true;
        QStringList failures;
        bool anyCandidateExists = false;
        const QString incompatible = mpvLibraryErrorText(MpvLibraryStatus::Incompatible);
        const QStringList candidates = mpvLibraryCandidates(search);
        qCInfo(lcKetupaVideo).noquote()
            << "Loading libmpv; candidates:" << candidates.join(QStringLiteral(", "));
        for (const QString &candidate : candidates) {
            // A bare name is looked up by the system loader; whether such a
            // file exists is not known, so it never counts as "present".
            const bool isPath = candidate.contains(QLatin1Char('/'));
            const bool exists = !isPath || QFileInfo::exists(candidate);
            anyCandidateExists |= isPath && exists;
            auto library = std::make_unique<QLibrary>(candidate);
            if (!library->load()) {
                // The loader's text names the missing dependency or symbol
                // version (dlerror() / the Windows error message).
                failures.append(exists ? library->errorString()
                                       : candidate + QStringLiteral(": file not found"));
                qCInfo(lcKetupaVideo).noquote() << "libmpv candidate failed:" << failures.last();
                continue;
            }
            QString missing;
            MpvApi api{};
            if (!resolve(*library, api, missing)) {
                qCWarning(lcKetupaVideo, "libmpv at %s lacks %s", qUtf8Printable(candidate),
                          qUtf8Printable(missing));
                failures.append(candidate + QStringLiteral(": missing function ") + missing);
                loaded.error = incompatible;
                loaded.status = MpvLibraryStatus::Incompatible;
                break;
            }
            // The headers' major version must match: minor versions only add.
            if ((api.clientApiVersion() >> 16) != (MPV_CLIENT_API_VERSION >> 16)) {
                const QString version = QStringLiteral("%1.%2").arg(
                    api.clientApiVersion() >> 16).arg(api.clientApiVersion() & 0xffff);
                qCWarning(lcKetupaVideo, "libmpv at %s has client API %s, KetupaView needs %d.x",
                          qUtf8Printable(candidate), qUtf8Printable(version),
                          MPV_CLIENT_API_VERSION >> 16);
                failures.append(QStringLiteral("%1: client API %2, built for %3.x")
                                    .arg(candidate, version)
                                    .arg(MPV_CLIENT_API_VERSION >> 16));
                loaded.error = incompatible;
                loaded.status = MpvLibraryStatus::Incompatible;
                break;
            }
            loaded.api = api;
            loaded.library = std::move(library);
            loaded.loaded = true;
            loaded.status = MpvLibraryStatus::Loaded;
            loaded.error.clear();
            const unsigned long apiVersion = loaded.api.clientApiVersion();
            qCInfo(lcKetupaVideo).noquote()
                << QStringLiteral("Loaded libmpv %1 (client API %2.%3, built against %4.%5)")
                       .arg(mpvLibraryFilePath())
                       .arg(apiVersion >> 16)
                       .arg(apiVersion & 0xffff)
                       .arg(MPV_CLIENT_API_VERSION >> 16)
                       .arg(MPV_CLIENT_API_VERSION & 0xffff);
            break;
        }
        loaded.details = failures.join(QStringLiteral("; "));
        if (!loaded.loaded && loaded.error.isEmpty()) {
            loaded.status = anyCandidateExists ? MpvLibraryStatus::NotLoadable
                                               : MpvLibraryStatus::NotFound;
            qCWarning(lcKetupaVideo, "libmpv could not be loaded: %s",
                      qUtf8Printable(loaded.details));
            loaded.error = mpvLibraryErrorText(loaded.status);
        }
    }
    if (!loaded.loaded && errorMessage != nullptr) {
        *errorMessage = loaded.error;
    }
    return loaded.loaded ? &loaded.api : nullptr;
}

const MpvApi &mpv()
{
    return state().api;
}

bool mpvLibraryLoaded() noexcept
{
    return state().loaded;
}

MpvLibraryStatus mpvLibraryStatus() noexcept
{
    return state().status;
}

QString mpvLibraryLoadDetails()
{
    return state().details;
}

QString mpvLibraryFilePath()
{
    const LoadedLibrary &loaded = state();
    if (!loaded.loaded) {
        return {};
    }
    // Ask the loader which file holds a resolved function: QLibrary only
    // knows the name it was given, which for a system lookup is a bare name.
    const auto *address = reinterpret_cast<const void *>(loaded.api.create);
#if defined(Q_OS_WIN)
    HMODULE module = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                  GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              static_cast<LPCWSTR>(address), &module)) {
        return {};
    }
    wchar_t path[32768];
    const DWORD length = ::GetModuleFileNameW(module, path, DWORD(std::size(path)));
    if (length == 0 || length >= std::size(path)) {
        return {};
    }
    return QDir::cleanPath(QString::fromWCharArray(path, int(length)));
#else
    Dl_info info{};
    if (::dladdr(address, &info) == 0 || info.dli_fname == nullptr) {
        return {};
    }
    return QDir::cleanPath(QFileInfo(QString::fromLocal8Bit(info.dli_fname)).absoluteFilePath());
#endif
}

} // namespace ketupaview::ui
