#include "mpv_library.h"

#include <QCoreApplication>
#include <QDir>
#include <QLibrary>

#include <memory>
#include <type_traits>

namespace ketupaview::ui {
namespace {

struct LoadedLibrary final {
    std::unique_ptr<QLibrary> library;
    MpvApi api{};
    QString error;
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

QStringList mpvLibraryCandidates()
{
    const QDir applicationDirectory(QCoreApplication::applicationDirPath());
    const QString name = QStringLiteral(KETUPAVIEW_MPV_LIBRARY_NAME);
#if defined(Q_OS_WIN)
    return {applicationDirectory.filePath(name)};
#else
    // A bundled copy (AppImage: usr/bin/../lib) first, then the system one.
    return {QDir::cleanPath(applicationDirectory.filePath(QStringLiteral("../lib/") + name)),
            applicationDirectory.filePath(name), name};
#endif
}

const MpvApi *loadMpvLibrary(QString *errorMessage)
{
    LoadedLibrary &loaded = state();
    if (!loaded.attempted) {
        loaded.attempted = true;
        QStringList failures;
        for (const QString &candidate : mpvLibraryCandidates()) {
            auto library = std::make_unique<QLibrary>(candidate);
            if (!library->load()) {
                failures.append(library->errorString());
                continue;
            }
            QString missing;
            MpvApi api{};
            if (!resolve(*library, api, missing)) {
                qWarning("libmpv at %s lacks %s", qUtf8Printable(candidate),
                         qUtf8Printable(missing));
                loaded.error = QCoreApplication::translate(
                    "MpvLibrary", "The installed video player library is not compatible.");
                break;
            }
            // The headers' major version must match: minor versions only add.
            if ((api.clientApiVersion() >> 16) != (MPV_CLIENT_API_VERSION >> 16)) {
                qWarning("libmpv at %s has client API %lu.%lu, KetupaView needs %d.x",
                         qUtf8Printable(candidate), api.clientApiVersion() >> 16,
                         api.clientApiVersion() & 0xffff, MPV_CLIENT_API_VERSION >> 16);
                loaded.error = QCoreApplication::translate(
                    "MpvLibrary", "The installed video player library is not compatible.");
                break;
            }
            loaded.api = api;
            loaded.library = std::move(library);
            loaded.loaded = true;
            loaded.error.clear();
            break;
        }
        if (!loaded.loaded && loaded.error.isEmpty()) {
            qWarning("libmpv could not be loaded: %s",
                     qUtf8Printable(failures.join(QStringLiteral("; "))));
            loaded.error = QCoreApplication::translate(
                "MpvLibrary",
                "The video player library could not be loaded, so videos cannot be played. "
                "It may be missing, or a library it needs (such as the graphics driver's "
                "Vulkan or OpenGL support) may not be installed.");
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

} // namespace ketupaview::ui
