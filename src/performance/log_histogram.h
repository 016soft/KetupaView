#pragma once

#include <QJsonObject>
#include <QtGlobal>

#include <array>

namespace ketupaview::ui {

// Fixed-size log-linear histogram of non-negative values: durations in
// nanoseconds, bytes or pixels. Each power of two is split into eight
// buckets, so a percentile is within about 6% of the true value while memory
// stays constant however long the app runs. Count, sum, mean, minimum and
// maximum are exact.
class LogHistogram final {
public:
    void add(qint64 value) noexcept;

    [[nodiscard]] qint64 count() const noexcept { return count_; }
    [[nodiscard]] qint64 sum() const noexcept { return sum_; }
    // Approximate value at `percent` (0-100); the first and last ranks are
    // the exact minimum and maximum. -1 when empty.
    [[nodiscard]] qint64 percentile(double percent) const noexcept;
    // Durations: {count, sum_ms, mean_ms, min_ms, p50_ms, p90_ms, p95_ms,
    // p99_ms, max_ms}.
    [[nodiscard]] QJsonObject toDurationJson() const;
    // Bytes, pixels: {count, sum, mean, min, p50, p90, max}.
    [[nodiscard]] QJsonObject toValueJson() const;

private:
    static constexpr int SubBucketBits = 3;
    static constexpr int SubBuckets = 1 << SubBucketBits;
    // Values below 2^MinExponent (about 1 µs or 1 KiB) share bucket 0; the
    // last bucket holds everything from 2^MaxExponent (about 9.8 hours or
    // 32 TiB) on.
    static constexpr int MinExponent = 10;
    static constexpr int MaxExponent = 45;
    static constexpr int BucketCount = 1 + (MaxExponent - MinExponent) * SubBuckets + 1;

    [[nodiscard]] static int bucketFor(qint64 value) noexcept;
    [[nodiscard]] static qint64 bucketMidpoint(int bucket) noexcept;

    std::array<quint32, BucketCount> buckets_{};
    qint64 count_ = 0;
    qint64 sum_ = 0;
    qint64 min_ = 0;
    qint64 max_ = 0;
};

} // namespace ketupaview::ui
