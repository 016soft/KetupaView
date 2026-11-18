#pragma once

#include "navigation_trace_record.h"

#include <QString>

#include <functional>

namespace ketupaview {
struct ViewerPreferences;
}

namespace ketupaview::ui {

// The run context a trace or report records for these preferences and the
// caches' current use.
[[nodiscard]] TraceRunContext traceRunContext(const ketupaview::ViewerPreferences &preferences,
                                              int decodedCacheCostKiB, int scaledCacheCostKiB);

// The user-facing performance diagnostics (Preferences → Diagnostics). While
// enabled, a NavigationTraceSession feeds a PerformanceReport that measures in
// memory; nothing is written until the app closes or the option is turned
// off. Then one JSON report goes to a new file in the report directory (the
// "diagnostics" folder beside KetupaView.ini), and only the newest
// MaxKeptReports reports are kept there.
//
// While measuring, the process's memory and the image caches' use are
// sampled every MemorySampleIntervalMilliseconds, so the report can compare
// the cache budget with what the process actually holds.
//
// A --perf-log trace takes precedence: while it records, diagnostics do not
// start. All functions are for the GUI thread.
class PerformanceDiagnostics final {
public:
    static constexpr int MaxKeptReports = 20;
    static constexpr int MemorySampleIntervalMilliseconds = 1000;

    struct CacheUse final {
        int decodedCacheCostKiB = -1;
        int scaledCacheCostKiB = -1;
    };
    using CacheUseProvider = std::function<CacheUse()>;

    // Sets where reports are written; call once at start-up.
    static void install(const QString &reportDirectory);
    // Starts or stops measuring; stopping writes the report.
    static void configure(bool enabled);
    // Writes the report of a running measurement (at exit).
    static void shutdown();
    // Reports the image caches' current use with each memory sample. The
    // owner of the caches installs it and clears it (empty function) before
    // they are destroyed; without one, samples carry process memory only.
    static void setCacheUseProvider(CacheUseProvider provider);
    // Takes one memory sample now (also done by the timer).
    static void sampleMemory();

    [[nodiscard]] static bool isMeasuring();
    [[nodiscard]] static QString reportDirectory();
    // The report written most recently in this process, or empty.
    [[nodiscard]] static QString lastReportPath();

    PerformanceDiagnostics() = delete;
};

} // namespace ketupaview::ui
