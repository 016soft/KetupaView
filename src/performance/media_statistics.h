#pragma once

#include "log_histogram.h"
#include "navigation_trace_record.h"

#include <QJsonArray>
#include <QString>

#include <map>
#include <tuple>
#include <utility>

namespace ketupaview::ui {

// What the session worked with, for PerformanceReport: image types, pixel and
// file sizes, and archive sizes, each split into size classes so that slow
// commands can be traced back to large inputs (a 35 MP JPEG, a 2 GiB RAR).
//
// - decoded images: every decode, including prefetches, cancelled decodes
//   and sharper (full-resolution) decodes, from the facts traceDecodedImage()
//   reports just before the decode span, by the image's full size;
// - storage reads: per source (file, ZIP by compression method, other
//   archive) the time spent waiting for storage, separately from the whole
//   archive member read (which adds decompression);
// - displayed images: commands by the type and size of the image they showed;
// - archives: commands by the type and size of the largest archive they used.
//
// Only categories, sizes and timings are kept, never names. Not thread-safe:
// PerformanceReport serializes the calls.
class MediaStatistics final {
public:
    void addEvent(const NavigationTraceRecord &record);
    void addOperation(const NavigationTraceRecord &record);

    [[nodiscard]] QJsonArray decodedImagesJson() const;
    [[nodiscard]] QJsonArray displayedImagesJson() const;
    [[nodiscard]] QJsonArray archivesJson() const;
    [[nodiscard]] QJsonArray storageReadsJson() const;

    [[nodiscard]] static QString megapixelClass(qint64 width, qint64 height);
    [[nodiscard]] static QString archiveSizeClass(qint64 bytes);
    [[nodiscard]] static QString zipCompressionName(qint64 method);

private:
    // What the events before a decode span said about it.
    struct PendingDecode final {
        qint64 format = -1;
        qint64 encodedBytes = -1;
        qint64 width = 0;
        qint64 height = 0;
        qint64 sourceWidth = 0;
        qint64 sourceHeight = 0;
        bool cancelled = false;
        qint64 storageNs = -1;
        qint64 storageBytes = 0;
        qint64 storageSource = -1;
        qint64 zipMethod = -1;
        qint64 memberReadNs = -1;
    };
    struct DecodedImages final {
        qint64 count = 0;
        qint64 prefetched = 0;
        qint64 sharper = 0;
        qint64 cancelled = 0;
        qint64 failed = 0;
        qint64 reduced = 0;
        LogHistogram width;
        LogHistogram height;
        LogHistogram pixels;
        LogHistogram sourcePixels;
        LogHistogram encodedBytes;
        LogHistogram decode;
        LogHistogram decodeExcludingRead;
    };
    struct StorageReads final {
        qint64 count = 0;
        qint64 bytesSum = 0;
        qint64 storageNsSum = 0;
        qint64 memberReads = 0;
        qint64 memberReadNsSum = 0;
        LogHistogram bytes;
        LogHistogram storage;
        LogHistogram memberRead;
    };
    // Commands sharing a type and size class, with their latencies.
    struct CommandGroup final {
        qint64 count = 0;
        std::map<QString, qint64> outcomes;
        LogHistogram sizes; // pixels or archive bytes
        LogHistogram commandToImageSet;
        LogHistogram commandToFirstPaint;
    };
    // Events of one decode arrive in order from one thread.
    using DecodeKey = std::pair<NavigationOperationId, quint32>;
    // type, size class
    using ClassKey = std::pair<QString, QString>;

    void addDecode(const NavigationTraceRecord &record, const PendingDecode &facts);
    void addStorageRead(const PendingDecode &facts);
    static void addToGroup(CommandGroup &group, const NavigationTraceRecord &record,
                           qint64 size);
    [[nodiscard]] static QJsonArray groupsJson(const std::map<ClassKey, CommandGroup> &groups,
                                               const char *typeName, const char *sizeName);

    std::map<DecodeKey, PendingDecode> pending_;
    std::map<ClassKey, DecodedImages> decoded_;
    std::map<ClassKey, CommandGroup> displayed_;
    std::map<ClassKey, CommandGroup> archives_;
    // source, compression
    std::map<ClassKey, StorageReads> storageReads_;
};

} // namespace ketupaview::ui
