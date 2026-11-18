#pragma once

#include "log_histogram.h"
#include "process_memory.h"

#include <QJsonObject>

namespace ketupaview::ui {

// One periodic look at the process: its memory and how much of it the image
// caches account for (KiB; -1 when no window reported its caches).
struct MemorySample final {
    ProcessMemory process;
    int decodedCacheCostKiB = -1;
    int scaledCacheCostKiB = -1;
};

// The memory part of PerformanceReport: the distribution of the sampled
// resident size, the sample with the largest resident size together with the
// cache use at that moment (so the memory outside the caches can be read
// off), the largest cache use seen and the last sample. Samples are periodic,
// so short spikes between them only show up in the operating system's peak
// resident figure, which the caller reads when the report is written.
//
// Not thread-safe: PerformanceReport serializes the calls.
class MemoryStatistics final {
public:
    void add(const MemorySample &sample);

    // Empty when nothing was sampled. A negative peak is left out.
    [[nodiscard]] QJsonObject toJson(int sampleIntervalMilliseconds,
                                     qint64 processPeakResidentBytes) const;

private:
    LogHistogram resident_;
    MemorySample residentPeak_;
    MemorySample last_;
    int decodedCachePeakKiB_ = -1;
    int scaledCachePeakKiB_ = -1;
    // Both caches at the same moment, not the sum of the two peaks.
    int cachesPeakKiB_ = -1;
};

} // namespace ketupaview::ui
