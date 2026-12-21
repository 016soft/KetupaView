# Benchmark setup: build and fixtures

For developers: build the benchmark targets in a Release agent tree and
generate deterministic archive fixtures. Next: [archive benchmarks](archive-benchmarks.md),
[navigation benchmarks](navigation-benchmarks.md) or the
[navigation trace](navigation-trace.md).

## Configure and build

Use the existing Release preset for measurements and a distinct agent build
directory. Follow [building](../building.md) for SDK and dependency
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

