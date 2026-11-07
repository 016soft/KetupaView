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

// Loads libmpv on first use and returns its functions, or nullptr with a
// translated explanation in `errorMessage` (details go to the log). A failed
// load is not retried in this session.
[[nodiscard]] const MpvApi *loadMpvLibrary(QString *errorMessage = nullptr);
// The loaded functions; only valid after loadMpvLibrary() succeeded.
[[nodiscard]] const MpvApi &mpv();
// Whether libmpv has been loaded into this process.
[[nodiscard]] bool mpvLibraryLoaded() noexcept;
// The files tried, in order. Windows only uses the application directory, so
// another libmpv on the search path can never be picked up instead.
[[nodiscard]] QStringList mpvLibraryCandidates();

} // namespace ketupaview::ui
