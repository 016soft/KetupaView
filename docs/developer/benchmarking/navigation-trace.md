# Interactive navigation trace

For developers and testers: record a `--perf-log` JSONL trace from the real
app, summarize it, and read it correctly. Build `ketupaview` and the fixtures
first: [setup](setup.md), which also defines `$build`.

## Record and summarize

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

## Trace privacy and interpretation

`--perf-log <absolute-file>` turns the recorder on from the command line (the
other switch is the aggregated
[performance diagnostics report](diagnostics-report.md)). It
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

## Suggested manual sequence

Validate with generated fixtures first. Then record
a cold A→B collection switch, warm A→B→A→B repeats, repeated Next Collection
presses during a slow operation, page navigation, and archives whose first
image is stored early or late. Use a new log for each session. If you later
measure a collection that you chose yourself, give it a neutral label such as
`user_selected_archive_cold`.

## Summarizer test

The summarizer's synthetic schema-v1 fixture test can also run without building
the app:

```powershell
python .\tests\navigation_trace_summarizer_tests.py .\tools\summarize_navigation_trace.py
```

```sh
python3 tests/python/navigation_trace_summarizer_tests.py tools/summarize_navigation_trace.py
```

When the project is configured with Python available, the same test is registered
as `ketupaview_navigation_trace_summarizer_tests` in CTest.

