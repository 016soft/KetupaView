#pragma once

#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/stream_cb.h>

#include <QString>
#include <QStringList>

// libmpv is opened at run time, the first time a video is played, instead of
// being linked: KetupaView starts without loading it (and its dependency
// chain, which on Linux is a large set of codec, audio and GPU libraries),
// never loads it while video playback is turned off, and still starts when
// the library or one of its own dependencies (such as the Vulkan loader on
// Windows) is missing; video playback then reports that it is unavailable.
// The pointers keep the exact signatures from the libmpv headers.

namespace ketupaview::ui {

struct MpvApi final {
    decltype(&::mpv_client_api_version) clientApiVersion;
    decltype(&::mpv_create) create;
    decltype(&::mpv_initialize) initialize;
    decltype(&::mpv_terminate_destroy) terminateDestroy;
    decltype(&::mpv_set_option_string) setOptionString;
    decltype(&::mpv_set_property_string) setPropertyString;
    decltype(&::mpv_get_property_string) getPropertyString;
    decltype(&::mpv_observe_property) observeProperty;
    decltype(&::mpv_command_async) commandAsync;
    decltype(&::mpv_wait_event) waitEvent;
    decltype(&::mpv_set_wakeup_callback) setWakeupCallback;
    decltype(&::mpv_request_log_messages) requestLogMessages;
    decltype(&::mpv_error_string) errorString;
    decltype(&::mpv_free) free;
    decltype(&::mpv_render_context_create) renderContextCreate;
    decltype(&::mpv_render_context_free) renderContextFree;
    decltype(&::mpv_render_context_render) renderContextRender;
    decltype(&::mpv_render_context_set_update_callback) renderContextSetUpdateCallback;
    decltype(&::mpv_stream_cb_add_ro) streamCbAddRo;
};

// Where loadMpvLibrary() looks. Normal playback uses Default; the packaged
// self-check (video_library_check.h) uses BundledOnly to make sure a package
// never passes because the build machine happens to have libmpv installed.
enum class MpvLibrarySearch {
    Default,     // Windows: the application directory. Other systems: the
                 // bundled copy, the application directory, then the system.
    BundledOnly, // Windows: the application directory. Other systems: only
                 // the bundled copy in ../lib next to the executable.
};

enum class MpvLibraryStatus {
    NotAttempted,
    Loaded,
    NotFound,     // no candidate file exists (or, by name, none was found)
    NotLoadable,  // a candidate exists but the loader refused it, usually
                  // because a library it needs is missing
    Incompatible, // loaded, but a function is missing or the API differs
};

// Loads libmpv on first use and returns its functions, or nullptr with a
// translated explanation in `errorMessage` (details go to the log). A failed
// load is not retried in this session, and the first call's search mode wins.
[[nodiscard]] const MpvApi *loadMpvLibrary(QString *errorMessage = nullptr,
                                           MpvLibrarySearch search = MpvLibrarySearch::Default);
// The loaded functions; only valid after loadMpvLibrary() succeeded.
[[nodiscard]] const MpvApi &mpv();
// Whether libmpv has been loaded into this process.
[[nodiscard]] bool mpvLibraryLoaded() noexcept;
[[nodiscard]] MpvLibraryStatus mpvLibraryStatus() noexcept;
// Untranslated technical details of the last load attempt (each candidate and
// why it failed), for logs and the self-check.
[[nodiscard]] QString mpvLibraryLoadDetails();
// Absolute path of the file the dynamic loader actually mapped, taken from the
// loaded module itself; empty when libmpv is not loaded.
[[nodiscard]] QString mpvLibraryFilePath();
// The files tried, in order. Windows only uses the application directory, so
// another libmpv on the search path can never be picked up instead.
[[nodiscard]] QStringList mpvLibraryCandidates(
    MpvLibrarySearch search = MpvLibrarySearch::Default);

} // namespace ketupaview::ui
