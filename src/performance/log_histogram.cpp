#include "log_histogram.h"

#include <QJsonValue>

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace ketupaview::ui {
namespace {

QJsonValue milliseconds(qint64 nanoseconds)
{
    if (nanoseconds < 0) {
        return QJsonValue(QJsonValue::Null);
    }
    // Three decimals (microsecond resolution) keep the report readable.
    return std::round(static_cast<double>(nanoseconds) / 1000.0) / 1000.0;
}

} // namespace

int LogHistogram::bucketFor(qint64 value) noexcept
{
    if (value < (qint64{1} << MinExponent)) {
        return 0;
    }
    const int exponent = std::bit_width(static_cast<quint64>(value)) - 1;
    if (exponent >= MaxExponent) {
        return BucketCount - 1;
    }
    const int subBucket =
        static_cast<int>((value >> (exponent - SubBucketBits)) & (SubBuckets - 1));
    return 1 + (exponent - MinExponent) * SubBuckets + subBucket;
}

qint64 LogHistogram::bucketMidpoint(int bucket) noexcept
{
    if (bucket <= 0) {
        return (qint64{1} << MinExponent) / 2;
    }
    if (bucket >= BucketCount - 1) {
        return qint64{1} << MaxExponent;
    }
    const int exponent = MinExponent + (bucket - 1) / SubBuckets;
    const int subBucket = (bucket - 1) % SubBuckets;
    const qint64 width = qint64{1} << (exponent - SubBucketBits);
    const qint64 lower = (qint64{SubBuckets} + subBucket) * width;
    return lower + width / 2;
}

void LogHistogram::add(qint64 added) noexcept
{
    const qint64 value = std::max<qint64>(0, added);
    quint32 &bucket = buckets_[static_cast<std::size_t>(bucketFor(value))];
    if (bucket < std::numeric_limits<quint32>::max()) {
        ++bucket;
    }
    if (count_ == 0) {
        min_ = value;
        max_ = value;
    } else {
        min_ = std::min(min_, value);
        max_ = std::max(max_, value);
    }
    ++count_;
    sum_ = value > std::numeric_limits<qint64>::max() - sum_
                 ? std::numeric_limits<qint64>::max()
                 : sum_ + value;
}

qint64 LogHistogram::percentile(double percent) const noexcept
{
    if (count_ == 0) {
        return -1;
    }
    // Nearest-rank: the smallest value with at least `percent` of the
    // samples at or below it.
    const double clamped = std::clamp(percent, 0.0, 100.0);
    const auto rank = std::max<qint64>(
        1, static_cast<qint64>(std::ceil(clamped / 100.0 * static_cast<double>(count_))));
    // The first and last ranks are known exactly.
    if (rank <= 1) {
        return min_;
    }
    if (rank >= count_) {
        return max_;
    }
    qint64 seen = 0;
    for (int bucket = 0; bucket < BucketCount; ++bucket) {
        seen += buckets_[static_cast<std::size_t>(bucket)];
        if (seen >= rank) {
            return std::clamp(bucketMidpoint(bucket), min_, max_);
        }
    }
    return max_;
}

QJsonObject LogHistogram::toDurationJson() const
{
    const bool empty = count_ == 0;
    QJsonObject object;
    object.insert(QStringLiteral("count"), count_);
    object.insert(QStringLiteral("sum_ms"), milliseconds(empty ? -1 : sum_));
    object.insert(QStringLiteral("mean_ms"), milliseconds(empty ? -1 : sum_ / count_));
    object.insert(QStringLiteral("min_ms"), milliseconds(empty ? -1 : min_));
    object.insert(QStringLiteral("p50_ms"), milliseconds(percentile(50)));
    object.insert(QStringLiteral("p90_ms"), milliseconds(percentile(90)));
    object.insert(QStringLiteral("p95_ms"), milliseconds(percentile(95)));
    object.insert(QStringLiteral("p99_ms"), milliseconds(percentile(99)));
    object.insert(QStringLiteral("max_ms"), milliseconds(empty ? -1 : max_));
    return object;
}

QJsonObject LogHistogram::toValueJson() const
{
    const bool empty = count_ == 0;
    const auto value = [empty](qint64 number) {
        return empty ? QJsonValue(QJsonValue::Null) : QJsonValue(number);
    };
    QJsonObject object;
    object.insert(QStringLiteral("count"), count_);
    object.insert(QStringLiteral("sum"), value(sum_));
    object.insert(QStringLiteral("mean"), value(empty ? 0 : sum_ / count_));
    object.insert(QStringLiteral("min"), value(min_));
    object.insert(QStringLiteral("p50"), value(percentile(50)));
    object.insert(QStringLiteral("p90"), value(percentile(90)));
    object.insert(QStringLiteral("max"), value(max_));
    return object;
}

} // namespace ketupaview::ui
