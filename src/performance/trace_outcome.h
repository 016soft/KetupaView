#pragma once

#include <QString>

namespace ketupaview::ui {

// How a traced navigation operation ended. The names are written to the
// trace file (see docs/developer/benchmarking/navigation-trace.md) and must
// stay stable; the enum makes a typo a compile error instead of a new,
// uncounted outcome category.
enum class TraceOutcome {
    Success,
    Error,
    Cancelled,
    // Superseded before display; a late duplicate is recorded separately.
    CancelledStale,
    ReplacedByNewer,
    Unavailable,
    IgnoredBusy,
    Boundary,
    Unchanged,
    // Merged into an identical queued listing.
    Coalesced,
    SkippedOrFailedCandidate,
};

[[nodiscard]] inline QString traceOutcomeName(TraceOutcome outcome)
{
    switch (outcome) {
    case TraceOutcome::Success: return QStringLiteral("success");
    case TraceOutcome::Error: return QStringLiteral("error");
    case TraceOutcome::Cancelled: return QStringLiteral("cancelled");
    case TraceOutcome::CancelledStale: return QStringLiteral("cancelled_stale");
    case TraceOutcome::ReplacedByNewer: return QStringLiteral("replaced_by_newer");
    case TraceOutcome::Unavailable: return QStringLiteral("unavailable");
    case TraceOutcome::IgnoredBusy: return QStringLiteral("ignored_busy");
    case TraceOutcome::Boundary: return QStringLiteral("boundary");
    case TraceOutcome::Unchanged: return QStringLiteral("unchanged");
    case TraceOutcome::Coalesced: return QStringLiteral("coalesced");
    case TraceOutcome::SkippedOrFailedCandidate:
        return QStringLiteral("skipped_or_failed_candidate");
    }
    return QStringLiteral("error");
}

} // namespace ketupaview::ui
