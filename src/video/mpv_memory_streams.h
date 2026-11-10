#pragma once

#include <QByteArray>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>

struct mpv_stream_cb_info;

namespace ketupaview::ui {

inline constexpr const char *MpvMemoryProtocol = "ketupa-memory";

// Archive members played from memory, by their ketupa-memory:// URL. mpv
// opens and reads streams on its own threads; each open stream keeps its
// buffer alive, so replacing the current entry never frees data in use.
struct MpvMemoryStreams final {
    std::mutex mutex;
    std::map<std::string, std::shared_ptr<const QByteArray>> buffers;
    std::uint64_t nextId = 1;
};

// mpv_stream_cb_open_ro_fn for MpvMemoryProtocol; userData is the
// MpvMemoryStreams registered with mpv_stream_cb_add_ro.
int openMpvMemoryStream(void *userData, char *uri, mpv_stream_cb_info *info);

} // namespace ketupaview::ui
