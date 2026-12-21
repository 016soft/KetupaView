# Benchmarking

For developers: the synthetic benchmarks, the opt-in navigation trace and the
performance diagnostics report, and how to compare measurements fairly.

Use generated fixtures and write all outputs under an ignored, task-specific
directory such as `build/agents/<task>/`. Archive-specific benchmark targets
are opt-in; the navigation and trace-overhead targets follow their own CMake
conditions. None are CTest timing gates.

## Pages

| Page | Use it to |
| --- | --- |
| [Setup](setup.md) | Configure a Release agent build with the benchmark targets and generate fixtures |
| [Archive benchmarks](archive-benchmarks.md) | Run ZIP/CBZ listing, member-read and member-reuse benchmarks; RAR samples |
| [Navigation benchmarks](navigation-benchmarks.md) | Run the synthetic navigation and trace-overhead benchmarks |
| [Navigation trace](navigation-trace.md) | Record a `--perf-log` trace from the real app, summarize it, and read it correctly |
| [Diagnostics report](diagnostics-report.md) | The format of the Preferences → Diagnostics performance report and its viewer |

## Available benchmarks

| Target / tool | Measures |
| --- | --- |
| `ketupaview_navigation_performance_benchmark` | End-to-end synthetic collection/image navigation stages, including metadata-only discovery, cold and warm switches, late ZIP members, folder opens, scaled-image caching, and first Qt canvas paint. Generates its own temporary fixtures. |
| `ketupaview_archive_listing_benchmark` + `run_archive_listing_benchmarks.py` | Production ZIP/CBZ listing against direct libarchive modes; counts entries, reads, skips, seeks, and working set. Reports paired raw samples and summary CSV. |
| `ketupaview_archive_member_read_benchmark` + `run_archive_member_benchmarks.py` | Generated ZIP/CBZ member reads using libarchive and indexed libzip, with content-hash checks and listing/read/decode/paint stage timings. |
| `ketupaview_archive_member_reuse_benchmark` + `run_archive_member_reuse_benchmarks.py` | Sequential reads of multiple members using libarchive, a fresh libzip handle per member, and a reused read-only libzip index. Reuse is a benchmark comparison mode, not the application's production handle policy. |
| `ketupaview_navigation_trace_overhead_benchmark` | JSONL recording overhead with a fake decoder and callback workload. It does not measure native image rendering. |
| Preferences → Diagnostics → Performance diagnostics | The same command and stage measurements as `--perf-log`, aggregated in memory over a whole session and written as one JSON report at exit. See [diagnostics report](diagnostics-report.md). |
| KetupaView `--perf-log` + `summarize_navigation_trace.py` | User-command-to-image-set/first-Qt-paint timings and instrumented stages from interactive runs. See [navigation trace](navigation-trace.md). |
| `ketupaview_rar_archive_tests` | Non-gating first/middle/last member-read p50 samples for stored RAR3/RAR5/CBR and a small solid-compressed RAR5 sample; also exercises the asynchronous viewer path. |

The three `ketupaview_archive_*_benchmark` targets require
`KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS=ON`, plus required libarchive and libzip.
`ketupaview_navigation_performance_benchmark` is added when archive libraries are
available. `ketupaview_navigation_trace_overhead_benchmark` is added regardless
of that option. The Python runners use only the standard library; use Python 3.10
or newer.

## Measurement and comparison notes

- Keep fixtures, settings, runs, and build type identical when comparing code
  revisions. Use the same machine, OS, Qt/archive dependencies, compiler, and
  Release configuration; record the revision and exact command with results.
- The archive runners perform a warmup per mode, then shuffle the paired mode
  order for each measured iteration. Use repeated runs (the default is 21) and
  compare distributions and operation counts, not a single sample. A one-run
  invocation only validates the workflow.
- The archive runners start a fresh process for each sample, but do not flush OS
  caches. The navigation benchmark's cold-switch cases create a fresh
  `MainWindow` and viewer caches per sample within one process. For interactive
  traces, restart KetupaView for a cold in-process sample and keep it open for
  warm revisits. None of these methods flushes OS or network-filesystem caches.
- `first_qt_paint` / `command_to_first_qt_paint` ends at a QWidget paint event; it
  does not measure compositor scheduling, monitor scan-out, or display
  presentation. Offscreen and WSL timings are not native desktop presentation
  evidence.
- CSV/JSONL output contains generated or user-selected trace data. Keep it in
  ignored `build/agents/<task>/` directories, do not commit it, and choose a new
  output name for each run. The runners and analyzer refuse to overwrite results.
- Configure and build each source revision in its own task-specific directory
  when comparing versions. The runners compare benchmark modes on the same
  current build; they do not require an obsolete pre-change executable.
