# Benchmarking KetupaView

This guide covers the current synthetic benchmarks and the opt-in
[interactive navigation trace](#interactive-navigation-trace). Use
generated fixtures and write all outputs under an ignored, task-specific
directory such as `build/agents/<task>/`. Archive-specific benchmark targets
are opt-in; the navigation and trace-overhead targets follow their own CMake
conditions. None are CTest timing gates.

## Available benchmarks

| Target / tool | Measures |
| --- | --- |
| `ketupaview_navigation_performance_benchmark` | End-to-end synthetic collection/image navigation stages, including metadata-only discovery, cold and warm switches, late ZIP members, folder opens, scaled-image caching, and first Qt canvas paint. Generates its own temporary fixtures. |
| `ketupaview_archive_listing_benchmark` + `run_archive_listing_benchmarks.py` | Production ZIP/CBZ listing against direct libarchive modes; counts entries, reads, skips, seeks, and working set. Reports paired raw samples and summary CSV. |
| `ketupaview_archive_member_read_benchmark` + `run_archive_member_benchmarks.py` | Generated ZIP/CBZ member reads using libarchive and indexed libzip, with content-hash checks and listing/read/decode/paint stage timings. |
| `ketupaview_archive_member_reuse_benchmark` + `run_archive_member_reuse_benchmarks.py` | Sequential reads of multiple members using libarchive, a fresh libzip handle per member, and a reused read-only libzip index. Reuse is a benchmark comparison mode, not the application's production handle policy. |
| `ketupaview_navigation_trace_overhead_benchmark` | JSONL recording overhead with a fake decoder and callback workload. It does not measure native image rendering. |
| Preferences → Diagnostics → Performance diagnostics | The same command and stage measurements as `--perf-log`, aggregated in memory over a whole session and written as one JSON report at exit. See [Performance diagnostics report](#performance-diagnostics-report). |
| KetupaView `--perf-log` + `summarize_navigation_trace.py` | User-command-to-image-set/first-Qt-paint timings and instrumented stages from interactive runs. See [Interactive navigation trace](#interactive-navigation-trace). |
| `ketupaview_rar_archive_tests` | Non-gating first/middle/last member-read p50 samples for stored RAR3/RAR5/CBR and a small solid-compressed RAR5 sample; also exercises the asynchronous viewer path. |

The three `ketupaview_archive_*_benchmark` targets require
`KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS=ON`, plus required libarchive and libzip.
`ketupaview_navigation_performance_benchmark` is added when archive libraries are
available. `ketupaview_navigation_trace_overhead_benchmark` is added regardless
of that option. The Python runners use only the standard library; use Python 3.10
or newer.

## Configure and build

Use the existing Release preset for measurements and a distinct agent build
directory. Follow [`development.md`](development.md) for SDK and dependency
setup. Do not reuse or clean an IDE build tree.

Windows PowerShell (from the repository root, in an x64 Visual Studio Developer
PowerShell):

```powershell
$env:QT_MSVC_ROOT = '<Qt 6.12.x msvc2022_64 directory>'
$env:VCPKG_ROOT = '<vcpkg checkout>'
$build = 'build/agents/benchmarking/windows-release'

cmake --preset windows-release -B $build -DKETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS=ON
cmake --build $build --target `
  ketupaview_archive_listing_benchmark `
  ketupaview_archive_member_read_benchmark `
  ketupaview_archive_member_reuse_benchmark `
  ketupaview_navigation_performance_benchmark `
  ketupaview_navigation_trace_overhead_benchmark
```

Build the ordinary app separately only if you will collect an interactive
`--perf-log` trace; that target also stages the image plugins:

```powershell
cmake --build $build --target ketupaview
```

Linux shell (from the repository root; set these using the paths for the chosen
Qt/vcpkg installation):

```bash
export QT_ROOT='<Qt 6.12.x gcc_64 SDK directory>'
export VCPKG_ROOT='<vcpkg checkout>'
export KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX='<vcpkg x64-linux installed prefix>'
# Optional when libzip is not discoverable from the dependency prefix:
export LIBZIP_DIR='<libzip prefix>/lib/cmake/libzip'
build='build/agents/benchmarking/linux-release'

cmake --preset linux-release -B "$build" -DKETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS=ON
cmake --build "$build" --target \
  ketupaview_archive_listing_benchmark \
  ketupaview_archive_member_read_benchmark \
  ketupaview_archive_member_reuse_benchmark \
  ketupaview_navigation_performance_benchmark \
  ketupaview_navigation_trace_overhead_benchmark
```

For interactive `--perf-log` traces, also build `ketupaview`:

```bash
cmake --build "$build" --target ketupaview
```

The presets require archive support. On Windows the manifest supplies libzip
and libarchive; Linux needs both discoverable to CMake. Qt/KImageFormats and the
image-decoder dependencies are still project configure requirements; see the
development guide for the full setup.

## Generate deterministic archive fixtures

The listing generator can make a tiny four-entry archive for a quick smoke run.
Its image-named payloads are not decoded by the listing benchmark.

Windows PowerShell:

```powershell
$build = 'build/agents/benchmarking/windows-release'
$listingFixtures = Join-Path $build 'fixtures/listing-small'
if (Test-Path $listingFixtures) { throw "Fixture directory exists: $listingFixtures" }
python .\tools\generate_archive_listing_fixtures.py $listingFixtures `
  --large-count-only --large-entries 4 --payload-bytes 16
```

Linux:

```bash
build='build/agents/benchmarking/linux-release'
listing_fixtures="$build/fixtures/listing-small"
test ! -e "$listing_fixtures" || { echo "Fixture directory exists: $listing_fixtures" >&2; exit 1; }
python3 tools/generate_archive_listing_fixtures.py "$listing_fixtures" \
  --large-count-only --large-entries 4 --payload-bytes 16
```

For member-read and reuse benchmarks, generate valid PNG-bearing ZIP/CBZ files.
The smallest valid fixture set has 317 entries so the early, middle, entry-315,
and late targets have distinct physical indexes. The generator creates four
archives (ZIP/CBZ, stored/deflate); filter the run to one archive/position for a
quick check.

```powershell
$memberFixtures = Join-Path $build 'fixtures/member-small'
if (Test-Path $memberFixtures) { throw "Fixture directory exists: $memberFixtures" }
python .\tools\generate_archive_member_fixtures.py $memberFixtures --entries 317
```

```bash
member_fixtures="$build/fixtures/member-small"
test ! -e "$member_fixtures" || { echo "Fixture directory exists: $member_fixtures" >&2; exit 1; }
python3 tools/generate_archive_member_fixtures.py "$member_fixtures" --entries 317
```

Both generators refuse an existing output directory. Preserve fixture roots for
comparisons; use a new name for each generated set.

## Run archive benchmarks

The commands below assume the build and fixtures above. Each runner refuses an
existing results directory. A one-run, zero-warmup invocation checks the path
and output format; use the defaults (21 measured runs and one warmup) or more
for a meaningful comparison.

For Windows benchmark executables, make the selected Qt and vcpkg runtime
available in the same Developer PowerShell:

```powershell
$buildRoot = (Resolve-Path $build).Path
$env:PATH = "$env:QT_MSVC_ROOT\bin;$buildRoot\vcpkg_installed\x64-windows\bin;$buildRoot;$env:PATH"
$env:QT_PLUGIN_PATH = Join-Path $env:QT_MSVC_ROOT 'plugins'
```

For Linux, add the selected Qt and dependency libraries before running the Qt
benchmarks:

```bash
export LD_LIBRARY_PATH="$QT_ROOT/lib:$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX/lib:$build/kimageformats-prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$QT_ROOT/plugins"
```

For Windows commands, use this Developer PowerShell and the same environment
for configuring, building, and running the targets.

Archive listing, Windows:

```powershell
$exe = Join-Path $build 'ketupaview_archive_listing_benchmark.exe'
$results = Join-Path $build 'results/listing-small'
python .\tools\run_archive_listing_benchmarks.py $exe $listingFixtures $results `
  --fixture-contains large_4_stored_16b.cbz `
  --runs 1 --warmups 0
Get-Content (Join-Path $results 'summary.csv')
```

Archive listing, Linux:

```bash
exe="$build/ketupaview_archive_listing_benchmark"
results="$build/results/listing-small"
python3 tools/run_archive_listing_benchmarks.py "$exe" "$listing_fixtures" "$results" \
  --fixture-contains large_4_stored_16b.cbz \
  --runs 1 --warmups 0
cat "$results/summary.csv"
```

The runner compares `production`, `all`, and `zip_seekable` modes by default.
It writes `raw_samples.csv` and `summary.csv`; the summary includes listing
p50/p95/worst, read/seek/skip counts, bytes, and peak working set.

For a quick member-read check, use the generated member fixture root and a fresh
output directory:

```powershell
$memberResults = Join-Path $build 'results/member-small'
$previousQpaPlatform = $env:QT_QPA_PLATFORM
try {
  $env:QT_QPA_PLATFORM = 'offscreen'
  python .\tools\run_archive_member_benchmarks.py `
    (Join-Path $build 'ketupaview_archive_member_read_benchmark.exe') `
    $memberFixtures $memberResults `
    --modes libarchive indexed --positions early `
    --archive-contains generated_317_deflate.zip --runs 1 --warmups 0
  if ($LASTEXITCODE -ne 0) { throw 'Member-read benchmark failed' }
  Get-Content (Join-Path $memberResults 'summary.csv')
} finally {
  if ($null -eq $previousQpaPlatform) {
    Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
  } else {
    $env:QT_QPA_PLATFORM = $previousQpaPlatform
  }
}
```

```bash
member_results="$build/results/member-small"
QT_QPA_PLATFORM=offscreen python3 tools/run_archive_member_benchmarks.py \
  "$build/ketupaview_archive_member_read_benchmark" \
  "$member_fixtures" "$member_results" \
  --modes libarchive indexed --positions early \
  --archive-contains generated_317_deflate.zip --runs 1 --warmups 0
cat "$member_results/summary.csv"
```

The reuse benchmark can be run over the same selected archive. Use fresh results
directories; both scripts validate member indexes and hashes.

The RAR test prints local member-read samples directly to stdout. These are
diagnostic samples, not a timing gate or a representative large-comic benchmark.
The solid-RAR fixture contains a short upstream compressed solid stream before
synthetic stored image members, so it exercises solid-stream scanning but does
not establish performance for large solid image collections. Record the library
version and storage medium with comparisons; the Windows agent run used local
NTFS and did not include a network mount.

```powershell
$reuseResults = Join-Path $build 'results/member-reuse-small'
python .\tools\run_archive_member_reuse_benchmarks.py `
  (Join-Path $build 'ketupaview_archive_member_reuse_benchmark.exe') `
  $memberFixtures $reuseResults `
  --archive-contains generated_317_deflate.zip --runs 1 --warmups 0
Get-Content (Join-Path $reuseResults 'summary.csv')
```

```bash
reuse_results="$build/results/member-reuse-small"
python3 tools/run_archive_member_reuse_benchmarks.py \
  "$build/ketupaview_archive_member_reuse_benchmark" \
  "$member_fixtures" "$reuse_results" \
  --archive-contains generated_317_deflate.zip --runs 1 --warmups 0
cat "$reuse_results/summary.csv"
```

The member runner validates selected-member SHA-256 and reports listing, open,
lookup, scan, read, extraction, decode, first-Qt-paint, and total timings. To
compare index reuse, the reuse runner compares `libarchive`, `libzip-fresh`, and
`libzip-reuse` and checks every member hash.

## Navigation and trace-overhead benchmarks

`ketupaview_navigation_performance_benchmark` generates its own temporary
fixtures, runs metadata, cold/warm navigation, late-member, folder, and scaled
image scenarios, then prints CSV-style samples and per-scenario p50/p95 rows to
stdout. It runs at least 20 switch pairs; the optional numeric argument requests
the warm-pair count but values below 20 are raised to 20. It is an integration
workload, not a tiny smoke test. Redirect output to a new file:

```powershell
$out = Join-Path $build 'results/navigation-performance.txt'
$resultsRoot = Split-Path $out
New-Item -ItemType Directory -Force -Path $resultsRoot | Out-Null
if (Test-Path $out) { throw "Output exists: $out" }
$previousQpaPlatform = $env:QT_QPA_PLATFORM
try {
  $env:QT_QPA_PLATFORM = 'offscreen'
  & (Join-Path $build 'ketupaview_navigation_performance_benchmark.exe') 20 > $out
  if ($LASTEXITCODE -ne 0) { throw 'Navigation benchmark failed' }
} finally {
  if ($null -eq $previousQpaPlatform) {
    Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
  } else {
    $env:QT_QPA_PLATFORM = $previousQpaPlatform
  }
}
```

```bash
out="$build/results/navigation-performance.txt"
mkdir -p "$(dirname "$out")"
test ! -e "$out" || { echo "Output exists: $out" >&2; exit 1; }
QT_QPA_PLATFORM=offscreen \
  "$build/ketupaview_navigation_performance_benchmark" 20 > "$out"
```

On Linux this example uses Qt offscreen painting. The benchmark forces the
canvas paint path if needed; that is not compositor/display-presentation time.
Use a separate native-desktop terminal for interactive trace collection; do not
carry `QT_QPA_PLATFORM=offscreen` into that run.
The trace-overhead target uses a fake decoder and a fixed 40-operation workload:

```powershell
$out = Join-Path $build 'results/trace-overhead.csv'
New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
if (Test-Path $out) { throw "Output exists: $out" }
& (Join-Path $build 'ketupaview_navigation_trace_overhead_benchmark.exe') > $out
if ($LASTEXITCODE -ne 0) { throw 'Trace overhead benchmark failed' }
```

```bash
out="$build/results/trace-overhead.csv"
mkdir -p "$(dirname "$out")"
test ! -e "$out" || { echo "Output exists: $out" >&2; exit 1; }
"$build/ketupaview_navigation_trace_overhead_benchmark" > "$out"
```

## Interactive navigation trace

Use the ordinary KetupaView binary and a generated fixture, on a desktop session
when you need to interact with the viewer. Open one generated archive, press
`Ctrl+Right` to visit a sibling and `Ctrl+Left` to return, then repeat that
round-trip at least 20 times for warm samples. Use a new absolute log path and
fresh summary paths for every session. Set
`KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE=1` for a separate scaled-cache A/B
run; keep the fixture and other preferences unchanged.

Windows PowerShell:

```powershell
$fixture = Join-Path $build 'fixtures/member-small/generated_317_deflate.zip'
$resultsRoot = Join-Path (Resolve-Path $build).Path 'results'
New-Item -ItemType Directory -Force -Path $resultsRoot | Out-Null
$log = Join-Path $resultsRoot 'navigation.jsonl'
if (Test-Path $log) { throw "Trace exists: $log" }
$previousQpaPlatform = $env:QT_QPA_PLATFORM
try {
  $env:QT_QPA_PLATFORM = 'windows'
  & (Join-Path $build 'ketupaview.exe') --perf-log $log `
    --perf-scenario synthetic_archive_navigation $fixture
} finally {
  if ($null -eq $previousQpaPlatform) {
    Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
  } else {
    $env:QT_QPA_PLATFORM = $previousQpaPlatform
  }
}
```

Linux desktop shell:

```bash
fixture="$build/fixtures/member-small/generated_317_deflate.zip"
results="$build/results"
mkdir -p "$results"
log="$(pwd -P)/$results/navigation.jsonl"
test ! -e "$log" || { echo "Trace exists: $log" >&2; exit 1; }
"$build/ketupaview" --perf-log "$log" \
  --perf-scenario synthetic_archive_navigation "$fixture"
```

After closing the application, summarize the trace (outputs must be new):

```powershell
$csv = Join-Path $build 'results/navigation-summary.csv'
$json = Join-Path $build 'results/navigation-summary.json'
python .\tools\summarize_navigation_trace.py $log --csv $csv --json $json
```

```bash
python3 tools/summarize_navigation_trace.py "$log" \
  --csv "$build/results/navigation-summary.csv" \
  --json "$build/results/navigation-summary.json"
```

See [Trace privacy and interpretation](#trace-privacy-and-interpretation)
for what the trace records and how to read it.

### Trace privacy and interpretation

`--perf-log <absolute-file>` turns the recorder on from the command line (the
other switch is the aggregated
[performance diagnostics report](#performance-diagnostics-report)). It
writes one schema-v1 JSONL session to exactly that file and refuses to
overwrite an existing log. It never writes next to an image or archive. Choose
a local destination yourself; KetupaView does not classify mounts. The trace
contains no paths, file or member names, server addresses, credentials, EXIF
data or image bytes. `collection_format` is only a category (`folder`, `zip`,
`cbz`, `7z`, `rar`, `cbr`, `image`, `other`). Keep host or share names out of
`--perf-scenario` labels (1–48 ASCII letters, digits, `_` or `-`).
`--perf-help` lists the options.

- The timing for an open command starts after its file dialog returns, so
  browsing time is excluded.
- Each command gets one operation ID, a `command_received` event and one
  terminal `operation_end` outcome. Work still unfinished at shutdown is
  reported as `incomplete`.
- Success percentiles include only `success` outcomes. Boundary, ignored
  (`ignored_busy`), coalesced, cancelled, failed and incomplete commands are
  counted separately.
- Stage spans overlap when work runs concurrently. Never add parent and child
  spans as if they ran in sequence.
- `warm_hit_observed` means an in-process cache hit was seen. It says nothing
  about OS or storage caches; `storage_cache_state` is always `unknown`.
  Restart the app for a cold in-process sample, and revisit targets in the
  same process for a warm sample.
- `first_paint` is the first QWidget canvas paint after an image is set.
  Compositor and display presentation are not measured.
- Linux aggregates QFile read/seek counts per archive operation. On Windows,
  libarchive uses its native wide-path opener, so OS-level I/O counts are not
  available.
- `operation_end` also gives `archive_bytes` (largest archive the command
  used), `container_format`, and the `image_format`, `image_width` and
  `image_height` of the image it displayed (`null` when not measured). Each
  decode reports `image_format` (a code; see `src/performance/image_trace.cpp`),
  `image_encoded_bytes` and `image_decoded_width`/`height` events just before
  its `image_decode` or `prefetch_decode` span.
- In ZIP member events, `zip_member_backend` is `1` for indexed libzip and `2`
  for libarchive. `zip_member_fallback` is `1` when a reference has no
  central-directory index, and `2` when libzip cannot decode a method that
  libarchive supports.

Suggested manual sequence: validate with generated fixtures first. Then record
a cold A→B collection switch, warm A→B→A→B repeats, repeated Next Collection
presses during a slow operation, page navigation, and archives whose first
image is stored early or late. Use a new log for each session. If you later
measure a collection that you chose yourself, give it a neutral label such as
`user_selected_archive_cold`.

The summarizer's synthetic schema-v1 fixture test can also run without building
the app:

```powershell
python .\tests\navigation_trace_summarizer_tests.py .\tools\summarize_navigation_trace.py
```

```sh
python3 tests/navigation_trace_summarizer_tests.py tools/summarize_navigation_trace.py
```

When the project is configured with Python available, the same test is registered
as `ketupaview_navigation_trace_summarizer_tests` in CTest.

### Performance diagnostics report

Users can turn the recorder on without the command line: **Preferences →
Diagnostics → Performance diagnostics** (`[logging] performanceDiagnostics`,
off by default). It runs the same `NavigationTraceSession` as `--perf-log`,
but its sink, `PerformanceReport`, keeps no records: it folds them into
fixed-size statistics, so memory stays bounded however long the app runs.
`PerformanceDiagnostics` writes the report to
`<settings folder>/diagnostics/performance-<yyyyMMdd-HHmmss>.json` when the
app exits or the option is turned off, keeps the newest 20 such files and
skips sessions without a command. A `--perf-log` trace takes precedence; the
diagnostics do not start while one records.

The report (`"report": "ketupaview_performance_diagnostics"`, schema 3)
contains:

- `session`: start/end (UTC), duration, command count, incomplete commands
  (still running at exit), duplicate completions and recorder errors;
- `settings`: scaling mode, auto-orientation, the decoded and scaled
  caches' configured budgets and their use when the session started, the
  archive entry limit and the loading options (`reduced_decoding`,
  `prefetch_pages_ahead`, `prefetch_threads`, `prefetch_memory_percent`), as
  in the trace's `run_context`;
- `commands`: one entry per command kind × `collection_format` ×
  `in_process_cache_state` with outcome counts and `command_to_image_set`,
  `command_to_first_paint` and `image_set_to_first_paint` distributions for
  successful commands;
- `collection_changes`: open/next/previous collection commands per format,
  with outcomes and cold/warm counts;
- `archives`: commands by the type (`zip`, `cbz`, `7z`, `rar`, `cbr`) and
  size class (`under_100_mib`, `100_mib_to_1_gib`, `1_to_4_gib`,
  `4_gib_and_more`) of the largest archive they listed or read, with the
  archive sizes and the command latencies;
- `displayed_images`: commands by the type and megapixel class
  (`under_4_mp`, `4_to_16_mp`, `16_to_32_mp`, `32_mp_and_more`) of the image
  they showed, cache hits included, with pixel counts and latencies;
- `decoded_images`: every decode by image type and megapixel class of the
  full image. That includes prefetches, cancelled decodes (still under their
  type, from the suffix if decoding had not found it) and sharper re-decodes
  of a reduced page. Each row has how many were `prefetched`, `cancelled`,
  `failed`, `reduced` (decoded at window size) or `sharper`; the decoded width,
  height and `pixels`; the full image's `source_pixels`; the encoded file or
  member size; the `decode` time (which includes reading the file or member);
  and `decode_excluding_read` (without the member read, or without a file's
  storage waits);
- `storage_reads`: per `source` (`file`, `zip`, `other_archive`) and
  `compression` (ZIP method: `stored`, `deflate`, ...), the time each decode
  waited for the disk or network share (`storage_read`) and the bytes read.
  `storage_mib_per_s` is computed over all reads together. For archive members
  there is also the whole `archive_member_read` and
  `member_read_beyond_storage_mean_ms`, the average time the member read added
  to the storage waits (decompression, plus opening the archive and finding
  the member). Storage waits are timed in the ZIP file source, the libarchive
  read callback (not on Windows) and the image file device;
- `stages`: every pipeline stage per thread with its count, the sum and
  maximum of its amount, and a duration distribution when it has one.
  Fast page turning shows up as `page_step_deferred` (one per step whose
  load waited) and `page_step_settled` (how long the page finally loaded
  waited); `page_step_interval` is the time between steps. The commands of
  skipped steps count as `replaced_by_newer`;
- `memory` (new in schema 3): the process memory and the image caches' use,
  sampled every `sample_interval_ms` (1 s) while measuring, at the start and
  before the report is written. The `settings` cache costs are only a
  snapshot from when the run context was set; these show the session.
  `process_peak_resident_bytes` is the operating system's high-water mark
  (Linux `VmHWM`, Windows peak working set) for the whole process lifetime,
  so it also catches spikes between samples and anything before measuring
  started. `sampled_resident_bytes` is the distribution of the samples.
  `at_sampled_resident_peak` and `last_sample` give, for one sample:
  `resident_bytes` (Linux `VmRSS`, Windows working set; includes shared
  libraries), `anonymous_resident_bytes` (Linux `RssAnon`),
  `committed_bytes` (Windows commit charge), `heap_in_use_bytes` and
  `heap_free_bytes` (glibc `mallinfo2`: memory handed out, and memory the
  allocator keeps free in its arenas instead of returning it), the decoded
  and scaled cache costs in KiB, and `resident_outside_caches_bytes`: what
  the cache budget does not cover. `decoded_cache_peak_cost_kib`,
  `scaled_cache_peak_cost_kib` and `caches_peak_cost_kib` (both together)
  are the largest sampled cache use. Fields a platform does not provide are
  left out. At exit the window is already closed, so no final sample is
  taken then.

Image types are a fixed vocabulary (`jpeg`, `png`, `webp`, `gif`, `heif`,
`avif`, `jxl`, `tiff`, `raw`, `video`, ...; anything unknown is `other`), so no
text from a file reaches the report. Duration distributions give `count`,
`sum_ms`, `mean_ms`, `min_ms`, `max_ms` (exact) and
`p50_ms`/`p90_ms`/`p95_ms`/`p99_ms`; size distributions (bytes, pixels) give
`count`, `sum`, `mean`, `min`, `max` (exact) and `p50`/`p90`. Percentiles come
from a log-linear histogram with eight buckets per power of two (within about
6%).

To look at a report, open `tools/performance_report_viewer.html` in a browser
(or the copy on the website,
<https://ketupaview.com/tools/performance-report-viewer.html>) and drop one or
more reports on it. It runs in the browser and uploads nothing. It
shows the session and settings, the memory samples, then sortable tables with min–max, p50–p90
and mean ranges for commands (choose command → first paint, command → image
set or image set → first paint, optionally merged per command), archives,
displayed and decoded images, storage reads, collection changes and pipeline
stages
(filtered by thread, with a total-time bar). The interpretation notes
of [Trace privacy and interpretation](#trace-privacy-and-interpretation)
apply: stage durations overlap, and `first_paint` excludes presentation.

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
