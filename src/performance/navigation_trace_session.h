#pragma once

#include "navigation_trace_writer.h"
#include "trace_outcome.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <cstdint>
#include <memory>

namespace ketupaview::ui {

class NavigationTraceSession final : public QObject {
public:
    NavigationTraceSession(const QString &absolutePath, const QString &scenario,
                           QString *errorMessage = nullptr, QObject *parent = nullptr);
    ~NavigationTraceSession() override;

    NavigationTraceSession(const NavigationTraceSession &) = delete;
    NavigationTraceSession &operator=(const NavigationTraceSession &) = delete;

    [[nodiscard]] bool isActive() const noexcept;

    [[nodiscard]] static NavigationOperationId beginCommand(const QString &kind,
                                                             const QString &input);
    static void completeOperation(NavigationOperationId operationId,
                                  TraceOutcome outcome) noexcept;
    static void setRunContext(bool autoOrientation, int scalingMode,
                              std::int64_t archiveEntryLimitBytes,
                              int decodedCacheCostKiB, int scaledCacheCostKiB);

private:
    struct Core;
    std::shared_ptr<Core> core_;
    quint64 observerSubscription_ = 0;
    qint64 lastEventLoopTickNs_ = 0;
    QTimer eventLoopTimer_;
    bool active_ = false;
};

[[nodiscard]] bool isValidNavigationPerfScenario(const QString &scenario) noexcept;

} // namespace ketupaview::ui
