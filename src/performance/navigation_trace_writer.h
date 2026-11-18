#pragma once

#include "navigation_trace_record.h"

#include <QString>

#include <memory>
#include <thread>

namespace ketupaview::ui {

// Streams a session's records to a new JSONL file (--perf-log) from a
// background thread through a bounded queue.
class NavigationTraceWriter final : public NavigationTraceSink {
public:
    explicit NavigationTraceWriter(const QString &absolutePath, QString *errorMessage = nullptr);
    ~NavigationTraceWriter() override;

    NavigationTraceWriter(const NavigationTraceWriter &) = delete;
    NavigationTraceWriter &operator=(const NavigationTraceWriter &) = delete;

    [[nodiscard]] bool isOpen() const noexcept;
    void accept(NavigationTraceRecord record, bool critical) noexcept override;
    void close(qint64 timeoutMilliseconds) noexcept override;
    [[nodiscard]] qint64 droppedRecords() const noexcept override;
    [[nodiscard]] qint64 queueWatermark() const noexcept override;
    [[nodiscard]] qint64 writerErrors() const noexcept override;

private:
    struct State;
    std::shared_ptr<State> state_;
    std::thread worker_;
    bool open_ = false;
};

} // namespace ketupaview::ui
