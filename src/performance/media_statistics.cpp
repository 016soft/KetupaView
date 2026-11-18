#include "media_statistics.h"

#include "image_trace.h"

#include <QJsonObject>

#include <algorithm>

namespace ketupaview::ui {
namespace {

// Decodes whose span never arrived (a dropped event) must not accumulate.
constexpr std::size_t MaxPendingDecodes = 256;

constexpr qint64 MiB = 1024LL * 1024LL;

QJsonObject countsJson(const std::map<QString, qint64> &counts)
{
    QJsonObject object;
    for (const auto &[name, count] : counts) {
        object.insert(name, count);
    }
    return object;
}

} // namespace

QString MediaStatistics::megapixelClass(qint64 width, qint64 height)
{
    if (width <= 0 || height <= 0) {
        return QStringLiteral("unknown");
    }
    const qint64 pixels = width * height;
    if (pixels < 4'000'000) {
        return QStringLiteral("under_4_mp");
    }
    if (pixels < 16'000'000) {
        return QStringLiteral("4_to_16_mp");
    }
    if (pixels < 32'000'000) {
        return QStringLiteral("16_to_32_mp");
    }
    return QStringLiteral("32_mp_and_more");
}

QString MediaStatistics::archiveSizeClass(qint64 bytes)
{
    if (bytes < 0) {
        return QStringLiteral("unknown");
    }
    if (bytes < 100 * MiB) {
        return QStringLiteral("under_100_mib");
    }
    if (bytes < 1024 * MiB) {
        return QStringLiteral("100_mib_to_1_gib");
    }
    if (bytes < 4096 * MiB) {
        return QStringLiteral("1_to_4_gib");
    }
    return QStringLiteral("4_gib_and_more");
}

QString MediaStatistics::zipCompressionName(qint64 method)
{
    switch (method) {
    case 0: return QStringLiteral("stored");
    case 8: return QStringLiteral("deflate");
    case 9: return QStringLiteral("deflate64");
    case 12: return QStringLiteral("bzip2");
    case 14: return QStringLiteral("lzma");
    case 93: return QStringLiteral("zstd");
    case 95: return QStringLiteral("xz");
    case 98: return QStringLiteral("ppmd");
    case 99: return QStringLiteral("aes");
    default: return QStringLiteral("other");
    }
}

void MediaStatistics::addEvent(const NavigationTraceRecord &record)
{
    const DecodeKey key{record.operationId, record.threadIndex};
    const auto pendingFacts = [this, &key]() -> PendingDecode & {
        if (!pending_.contains(key) && pending_.size() >= MaxPendingDecodes) {
            pending_.clear();
        }
        return pending_[key];
    };
    switch (record.stage) {
    case NavigationPerfStage::ImageFormat:
        pendingFacts().format = record.amount;
        return;
    case NavigationPerfStage::ImageEncodedBytes:
        pendingFacts().encodedBytes = record.flag ? record.amount : -1;
        return;
    case NavigationPerfStage::ImageDecodedWidth:
        pendingFacts().width = record.amount;
        return;
    case NavigationPerfStage::ImageDecodedHeight:
        pendingFacts().height = record.amount;
        return;
    case NavigationPerfStage::ImageSourceWidth:
        pendingFacts().sourceWidth = record.amount;
        return;
    case NavigationPerfStage::ImageSourceHeight:
        pendingFacts().sourceHeight = record.amount;
        return;
    case NavigationPerfStage::ImageDecodeCancelled:
        pendingFacts().cancelled = true;
        return;
    case NavigationPerfStage::StorageRead: {
        PendingDecode &facts = pendingFacts();
        facts.storageNs = record.durationNs;
        facts.storageBytes = record.amount;
        return;
    }
    case NavigationPerfStage::StorageReadSource:
        pendingFacts().storageSource = record.amount;
        return;
    case NavigationPerfStage::ZipMemberCompression:
        pendingFacts().zipMethod = record.amount;
        return;
    case NavigationPerfStage::ArchiveMemberRead:
        pendingFacts().memberReadNs = record.durationNs;
        return;
    case NavigationPerfStage::ImageDecode:
    case NavigationPerfStage::PrefetchDecode:
    case NavigationPerfStage::FullResolutionDecode:
        break;
    default:
        return;
    }
    const auto found = pending_.find(key);
    if (found == pending_.end()) {
        return;
    }
    const PendingDecode facts = found->second;
    pending_.erase(found);
    addStorageRead(facts);
    if (facts.format >= 0) {
        addDecode(record, facts);
    }
}

void MediaStatistics::addDecode(const NavigationTraceRecord &record, const PendingDecode &facts)
{
    // Classed by the image's own size, also when it was decoded smaller.
    const bool sourceKnown = facts.sourceWidth > 0 && facts.sourceHeight > 0;
    const qint64 fullWidth = sourceKnown ? facts.sourceWidth : facts.width;
    const qint64 fullHeight = sourceKnown ? facts.sourceHeight : facts.height;
    DecodedImages &images = decoded_[{imageFormatTraceName(facts.format),
                                      megapixelClass(fullWidth, fullHeight)}];
    ++images.count;
    if (record.stage == NavigationPerfStage::PrefetchDecode) {
        ++images.prefetched;
    } else if (record.stage == NavigationPerfStage::FullResolutionDecode) {
        ++images.sharper;
    }
    // The decode span's flag says whether pixels came out.
    if (!record.flag) {
        ++(facts.cancelled ? images.cancelled : images.failed);
        return;
    }
    if (sourceKnown && facts.width * facts.height < facts.sourceWidth * facts.sourceHeight) {
        ++images.reduced;
    }
    images.width.add(facts.width);
    images.height.add(facts.height);
    images.pixels.add(facts.width * facts.height);
    if (fullWidth > 0 && fullHeight > 0) {
        images.sourcePixels.add(fullWidth * fullHeight);
    }
    if (facts.encodedBytes >= 0) {
        images.encodedBytes.add(facts.encodedBytes);
    }
    images.decode.add(record.durationNs);
    // An archive member is read whole before decoding; a file is read while
    // decoding, so only its storage waits are known.
    const qint64 readNs = facts.memberReadNs >= 0 ? facts.memberReadNs
                                                   : std::max<qint64>(0, facts.storageNs);
    images.decodeExcludingRead.add(std::max<qint64>(0, record.durationNs - readNs));
}

void MediaStatistics::addStorageRead(const PendingDecode &facts)
{
    if (facts.storageSource < 0 || facts.storageNs < 0) {
        return;
    }
    QString source;
    QString compression;
    if (facts.storageSource == 0) {
        source = QStringLiteral("file");
        compression = QStringLiteral("none");
    } else if (facts.zipMethod >= 0) {
        source = QStringLiteral("zip");
        compression = zipCompressionName(facts.zipMethod);
    } else {
        source = QStringLiteral("other_archive");
        compression = QStringLiteral("unknown");
    }
    StorageReads &reads = storageReads_[{source, compression}];
    ++reads.count;
    reads.bytesSum += facts.storageBytes;
    reads.storageNsSum += facts.storageNs;
    reads.bytes.add(facts.storageBytes);
    reads.storage.add(facts.storageNs);
    if (facts.memberReadNs >= 0) {
        ++reads.memberReads;
        reads.memberReadNsSum += facts.memberReadNs;
        reads.memberRead.add(facts.memberReadNs);
    }
}

void MediaStatistics::addToGroup(CommandGroup &group, const NavigationTraceRecord &record,
                                 qint64 size)
{
    ++group.count;
    ++group.outcomes[record.outcome.isEmpty() ? QStringLiteral("unknown") : record.outcome];
    group.sizes.add(size);
    if (record.outcome != QLatin1StringView("success")) {
        return;
    }
    if (record.commandToImageSetNs >= 0) {
        group.commandToImageSet.add(record.commandToImageSetNs);
    }
    if (record.commandToFirstPaintNs >= 0) {
        group.commandToFirstPaint.add(record.commandToFirstPaintNs);
    }
}

void MediaStatistics::addOperation(const NavigationTraceRecord &record)
{
    if (record.imageFormat >= 0 && record.imageWidth > 0 && record.imageHeight > 0) {
        addToGroup(displayed_[{imageFormatTraceName(record.imageFormat),
                               megapixelClass(record.imageWidth, record.imageHeight)}],
                   record, record.imageWidth * record.imageHeight);
    }
    if (record.archiveBytes >= 0) {
        // Where the image came from when one was shown, otherwise the
        // collection the command switched to.
        QString format = record.containerFormat;
        if (format.isEmpty() || format == QLatin1StringView("folder")) {
            format = record.collectionFormat;
        }
        addToGroup(archives_[{format.isEmpty() ? QStringLiteral("unknown") : format,
                              archiveSizeClass(record.archiveBytes)}],
                   record, record.archiveBytes);
    }
}

QJsonArray MediaStatistics::decodedImagesJson() const
{
    QJsonArray result;
    for (const auto &[key, images] : decoded_) {
        result.append(QJsonObject{
            {QStringLiteral("image_format"), key.first},
            {QStringLiteral("size_class"), key.second},
            {QStringLiteral("count"), images.count},
            {QStringLiteral("prefetched"), images.prefetched},
            {QStringLiteral("sharper"), images.sharper},
            {QStringLiteral("cancelled"), images.cancelled},
            {QStringLiteral("failed"), images.failed},
            {QStringLiteral("reduced"), images.reduced},
            {QStringLiteral("width_px"), images.width.toValueJson()},
            {QStringLiteral("height_px"), images.height.toValueJson()},
            {QStringLiteral("pixels"), images.pixels.toValueJson()},
            {QStringLiteral("source_pixels"), images.sourcePixels.toValueJson()},
            {QStringLiteral("encoded_bytes"), images.encodedBytes.toValueJson()},
            {QStringLiteral("decode"), images.decode.toDurationJson()},
            {QStringLiteral("decode_excluding_read"),
             images.decodeExcludingRead.toDurationJson()},
        });
    }
    return result;
}

QJsonArray MediaStatistics::groupsJson(const std::map<ClassKey, CommandGroup> &groups,
                                       const char *typeName, const char *sizeName)
{
    QJsonArray result;
    for (const auto &[key, group] : groups) {
        result.append(QJsonObject{
            {QLatin1StringView(typeName), key.first},
            {QStringLiteral("size_class"), key.second},
            {QStringLiteral("count"), group.count},
            {QStringLiteral("outcomes"), countsJson(group.outcomes)},
            {QLatin1StringView(sizeName), group.sizes.toValueJson()},
            {QStringLiteral("command_to_image_set"), group.commandToImageSet.toDurationJson()},
            {QStringLiteral("command_to_first_paint"),
             group.commandToFirstPaint.toDurationJson()},
        });
    }
    return result;
}

QJsonArray MediaStatistics::displayedImagesJson() const
{
    return groupsJson(displayed_, "image_format", "pixels");
}

QJsonArray MediaStatistics::archivesJson() const
{
    return groupsJson(archives_, "archive_format", "archive_bytes");
}

QJsonArray MediaStatistics::storageReadsJson() const
{
    QJsonArray result;
    for (const auto &[key, reads] : storageReads_) {
        QJsonObject row{
            {QStringLiteral("source"), key.first},
            {QStringLiteral("compression"), key.second},
            {QStringLiteral("count"), reads.count},
            {QStringLiteral("bytes"), reads.bytes.toValueJson()},
            {QStringLiteral("storage_read"), reads.storage.toDurationJson()},
        };
        // Throughput over all reads together, so tiny reads do not dominate.
        if (reads.storageNsSum > 0) {
            row.insert(QStringLiteral("storage_mib_per_s"),
                       static_cast<double>(reads.bytesSum) / MiB /
                           (static_cast<double>(reads.storageNsSum) / 1e9));
        }
        if (reads.memberReads > 0) {
            row.insert(QStringLiteral("archive_member_read"),
                       reads.memberRead.toDurationJson());
            // What a member read adds to waiting for storage: mostly
            // decompression (plus opening the archive and finding the member).
            row.insert(QStringLiteral("member_read_beyond_storage_mean_ms"),
                       static_cast<double>(reads.memberReadNsSum - reads.storageNsSum) /
                           reads.memberReads / 1e6);
        }
        result.append(row);
    }
    return result;
}

} // namespace ketupaview::ui
