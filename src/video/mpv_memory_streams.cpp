#include "mpv_memory_streams.h"

#include <mpv/client.h>
#include <mpv/stream_cb.h>

#include <algorithm>
#include <cstring>

namespace ketupaview::ui {
namespace {

struct MemoryStreamCursor final {
    std::shared_ptr<const QByteArray> data;
    std::int64_t position = 0;
};

std::int64_t readMemoryStream(void *cookie, char *buffer, std::uint64_t byteCount)
{
    auto *cursor = static_cast<MemoryStreamCursor *>(cookie);
    const std::int64_t remaining = cursor->data->size() - cursor->position;
    const auto count = static_cast<std::int64_t>(
        std::min<std::uint64_t>(byteCount, static_cast<std::uint64_t>(std::max<std::int64_t>(remaining, 0))));
    if (count > 0) {
        std::memcpy(buffer, cursor->data->constData() + cursor->position,
                    static_cast<std::size_t>(count));
        cursor->position += count;
    }
    return count;
}

std::int64_t seekMemoryStream(void *cookie, std::int64_t offset)
{
    auto *cursor = static_cast<MemoryStreamCursor *>(cookie);
    if (offset < 0 || offset > cursor->data->size()) {
        return MPV_ERROR_GENERIC;
    }
    cursor->position = offset;
    return offset;
}

std::int64_t memoryStreamSize(void *cookie)
{
    return static_cast<MemoryStreamCursor *>(cookie)->data->size();
}

void closeMemoryStream(void *cookie)
{
    delete static_cast<MemoryStreamCursor *>(cookie);
}

} // namespace

int openMpvMemoryStream(void *userData, char *uri, mpv_stream_cb_info *info)
{
    auto *streams = static_cast<MpvMemoryStreams *>(userData);
    std::shared_ptr<const QByteArray> data;
    {
        const std::lock_guard lock(streams->mutex);
        if (const auto found = streams->buffers.find(uri); found != streams->buffers.end()) {
            data = found->second;
        }
    }
    if (!data) {
        return MPV_ERROR_LOADING_FAILED;
    }
    info->cookie = new MemoryStreamCursor{std::move(data)};
    info->read_fn = readMemoryStream;
    info->seek_fn = seekMemoryStream;
    info->size_fn = memoryStreamSize;
    info->close_fn = closeMemoryStream;
    return 0;
}

} // namespace ketupaview::ui
