#pragma once

#include "navigation_trace_record.h"
#include "trace_outcome.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <cstdint>
#include <memory>

namespace ketupaview::ui {

class NavigationTraceRecorder;

// Records navigation commands from beginCommand() to their outcome, with the
// pipeline stages NavigationPerformance reports in between, and hands the
// records to a sink; NavigationTraceRecorder does the bookkeeping. Only one
// session records at a time; a second one stays inactive. Create and destroy
// sessions on the GUI thread.

class NavigationTraceSession final : public QObject {
public:

    // --perf-log: streams JSONL to a new file at `absolutePath`.
    NavigationTraceSession(const QString &absolutePath, const QString &scenario,
                           QString *errorMessage = nullptr, QObject *parent = nullptr);
    // Any other sink; `mode` names it in the session_start record.
    NavigationTraceSession(std::shared_ptr<NavigationTraceSink> sink, const QString &scenario,
                           const QString &mode, QObject *parent = nullptr);
    ~NavigationTraceSession() override;

    NavigationTraceSession(const NavigationTraceSession &) = delete;
    NavigationTraceSession &operator=(const NavigationTraceSession &) = delete;

    [[nodiscard]] bool isActive() const noexcept;
    // Whether any session is currently recording.
    [[nodiscard]] static bool isRecording();

    [[nodiscard]] static NavigationOperationId beginCommand(const QString &kind,
                                                             const QString &input);
    static void completeOperation(NavigationOperationId operationId,
                                  TraceOutcome outcome) noexcept;
    static void setRunContext(const TraceRunContext &context);
    // Kept for callers that only know the original fields.
    static void setRunContext(bool autoOrientation, int scalingMode,
                              std::int64_t archiveEntryLimitBytes,
                              int decodedCacheCostKiB, int scaledCacheCostKiB);

private:
    void start(std::shared_ptr<NavigationTraceSink> sink, const QString &scenario,
               const QString &mode);

    std::shared_ptr<NavigationTraceRecorder> core_;
    quint64 observerSubscription_ = 0;
    qint64 lastEventLoopTickNs_ = 0;
    QTimer eventLoopTimer_;
    bool active_ = false;
};

[[nodiscard]] bool isValidNavigationPerfScenario(const QString &scenario) noexcept;

} // namespace ketupaview::ui
