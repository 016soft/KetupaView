#include "memory_statistics.h"

#include <algorithm>

namespace ketupaview::ui {
namespace {

int cachesKiB(const MemorySample &sample)
{
    if (sample.decodedCacheCostKiB < 0 && sample.scaledCacheCostKiB < 0) {
        return -1;
    }
    return std::max(0, sample.decodedCacheCostKiB) + std::max(0, sample.scaledCacheCostKiB);
}

void insertKnown(QJsonObject &object, const QString &key, qint64 value)
{
    if (value >= 0) {
        object.insert(key, value);
    }
}

QJsonObject sampleJson(const MemorySample &sample)
{
    const ProcessMemory &process = sample.process;
    QJsonObject json;
    insertKnown(json, QStringLiteral("resident_bytes"), process.residentBytes);
    insertKnown(json, QStringLiteral("anonymous_resident_bytes"), process.anonymousResidentBytes);
    insertKnown(json, QStringLiteral("committed_bytes"), process.committedBytes);
    insertKnown(json, QStringLiteral("heap_in_use_bytes"), process.heapInUseBytes);
    insertKnown(json, QStringLiteral("heap_free_bytes"), process.heapFreeBytes);
    insertKnown(json, QStringLiteral("decoded_cache_cost_kib"), sample.decodedCacheCostKiB);
    insertKnown(json, QStringLiteral("scaled_cache_cost_kib"), sample.scaledCacheCostKiB);
    // What the cache budget does not cover: libraries, decodes in flight,
    // the window, allocator overhead and retained free heap.
    const int caches = cachesKiB(sample);
    if (process.residentBytes >= 0 && caches >= 0) {
        json.insert(QStringLiteral("resident_outside_caches_bytes"),
                    process.residentBytes - static_cast<qint64>(caches) * 1024);
    }
    return json;
}

} // namespace

void MemoryStatistics::add(const MemorySample &sample)
{
    if (sample.process.residentBytes >= 0) {
        resident_.add(sample.process.residentBytes);
        if (sample.process.residentBytes > residentPeak_.process.residentBytes) {
            residentPeak_ = sample;
        }
    }
    decodedCachePeakKiB_ = std::max(decodedCachePeakKiB_, sample.decodedCacheCostKiB);
    scaledCachePeakKiB_ = std::max(scaledCachePeakKiB_, sample.scaledCacheCostKiB);
    cachesPeakKiB_ = std::max(cachesPeakKiB_, cachesKiB(sample));
    last_ = sample;
}

QJsonObject MemoryStatistics::toJson(int sampleIntervalMilliseconds,
                                     qint64 processPeakResidentBytes) const
{
    if (resident_.count() == 0 && cachesPeakKiB_ < 0) {
        return {};
    }
    QJsonObject json;
    json.insert(QStringLiteral("sample_interval_ms"), sampleIntervalMilliseconds);
    insertKnown(json, QStringLiteral("process_peak_resident_bytes"), processPeakResidentBytes);
    if (resident_.count() > 0) {
        json.insert(QStringLiteral("sampled_resident_bytes"), resident_.toValueJson());
        json.insert(QStringLiteral("at_sampled_resident_peak"), sampleJson(residentPeak_));
    }
    insertKnown(json, QStringLiteral("decoded_cache_peak_cost_kib"), decodedCachePeakKiB_);
    insertKnown(json, QStringLiteral("scaled_cache_peak_cost_kib"), scaledCachePeakKiB_);
    insertKnown(json, QStringLiteral("caches_peak_cost_kib"), cachesPeakKiB_);
    json.insert(QStringLiteral("last_sample"), sampleJson(last_));
    return json;
}

} // namespace ketupaview::ui
