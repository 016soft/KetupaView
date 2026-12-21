# Archive benchmarks

For developers: run the ZIP/CBZ listing, member-read and member-reuse
benchmarks and read their CSV output. Build the targets and fixtures first:
[setup](setup.md).

The commands below assume the `$build` tree and fixture variables from
[setup](setup.md). Each runner refuses an
existing results directory. A one-run, zero-warmup invocation checks the path
and output format; use the defaults (21 measured runs and one warmup) or more
for a meaningful comparison.

## Runtime environment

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

## Archive listing

Windows:

```powershell
$exe = Join-Path $build 'ketupaview_archive_listing_benchmark.exe'
$results = Join-Path $build 'results/listing-small'
python .\tools\run_archive_listing_benchmarks.py $exe $listingFixtures $results `
  --fixture-contains large_4_stored_16b.cbz `
  --runs 1 --warmups 0
Get-Content (Join-Path $results 'summary.csv')
```

Linux:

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

## Member reads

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

## Member reuse

The reuse benchmark can be run over the same selected archive. Use fresh results
directories; both scripts validate member indexes and hashes.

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

## RAR samples

`ketupaview_rar_archive_tests` prints local member-read samples directly to stdout. These are
diagnostic samples, not a timing gate or a representative large-comic benchmark.
The solid-RAR fixture contains a short upstream compressed solid stream before
synthetic stored image members, so it exercises solid-stream scanning but does
not establish performance for large solid image collections. Record the library
version and storage medium with comparisons; the Windows agent run used local
NTFS and did not include a network mount.
