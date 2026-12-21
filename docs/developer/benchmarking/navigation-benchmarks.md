# Navigation and trace-overhead benchmarks

For developers: run the synthetic end-to-end navigation benchmark and the
trace-recording overhead benchmark. Build the targets first: [setup](setup.md), which also defines `$build`.

## Navigation performance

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

## Trace overhead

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

