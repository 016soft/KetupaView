#pragma once

#include <atomic>
#include <memory>
#include <utility>

namespace ketupaview::ui::detail {

template <typename Work>
bool runIfGenerationCurrent(const std::shared_ptr<std::atomic<quint64>> &generationToken,
                            quint64 generation, Work &&work)
{
    // Skip expensive decoding if a newer request superseded this worker before it started.
    if (generationToken->load(std::memory_order_acquire) != generation) {
        return false;
    }
    std::forward<Work>(work)();
    return true;
}

} // namespace ketupaview::ui::detail
