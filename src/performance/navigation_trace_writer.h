#pragma once

#include "navigation_performance.h"

#include <QString>

#include <memory>
#include <thread>
#include <cstdint>

namespace ketupaview::ui {

struct NavigationTraceRecord final {
    enum class Type : quint8 { SessionStart, Event, OperationEnd, Context, SessionEnd };

    Type type = Type::Event;
    NavigationOperationId operationId = 0;
    qint64 timestampNs = 0;
    NavigationPerfStage stage = NavigationPerfStage::OperationStart;
    NavigationPerfThread thread = NavigationPerfThread::Other;
    qint64 durationNs = 0;
    qint64 amount = 0;
    bool flag = false;
    QString sessionId;
    QString scenario;
    QString kind;
    QString input;
    QString outcome;
    QString inProcessCacheState;
    QString direction;
    QString collectionFormat;
    QString platform;
    QString build;
    QString errorCode;
    QString scalingMode;
    qint64 commandToImageSetNs = -1;
    qint64 commandToFirstPaintNs = -1;
    qint64 imageSetToFirstPaintNs = -1;
    qint64 operationAgeNs = -1;
    qint64 droppedEvents = 0;
    qint64 incompleteOperations = 0;
    qint64 duplicateCompletions = 0;
    qint64 queueWatermark = 0;
    qint64 writerErrors = 0;
    bool autoOrientation = false;
    bool imageCacheEnabled = true;
    bool scaledImageCacheEnabled = true;
    bool imageCacheHit = false;
    bool listingCacheHit = false;
    bool imageCacheMiss = false;
    bool listingCacheMiss = false;
    std::int64_t archiveEntryLimitBytes = -1;
    int decodedCacheCostKiB = -1;
    int scaledCacheCostKiB = -1;
};

class NavigationTraceWriter final {
public:
    explicit NavigationTraceWriter(const QString &absolutePath, QString *errorMessage = nullptr);
    ~NavigationTraceWriter();

    NavigationTraceWriter(const NavigationTraceWriter &) = delete;
    NavigationTraceWriter &operator=(const NavigationTraceWriter &) = delete;

    [[nodiscard]] bool isOpen() const noexcept;
    void enqueue(NavigationTraceRecord record, bool critical = false) noexcept;
    void stop(qint64 timeoutMilliseconds = 2000) noexcept;
    [[nodiscard]] qint64 droppedRecords() const noexcept;
    [[nodiscard]] qint64 queueWatermark() const noexcept;
    [[nodiscard]] qint64 writerErrors() const noexcept;

private:
    struct State;
    std::shared_ptr<State> state_;
    std::thread worker_;
    bool open_ = false;
};

} // namespace ketupaview::ui
