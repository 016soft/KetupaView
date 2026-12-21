# Performance diagnostics report

For developers: how the opt-in report from **Preferences → Diagnostics** is
produced and what every field means. The user view is in
[logs and performance diagnostics](../../user/diagnostics.md#performance-diagnostics).

## How it is recorded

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

## Report contents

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

## Value formats

Image types are a fixed vocabulary (`jpeg`, `png`, `webp`, `gif`, `heif`,
`avif`, `jxl`, `tiff`, `raw`, `video`, ...; anything unknown is `other`), so no
text from a file reaches the report. Duration distributions give `count`,
`sum_ms`, `mean_ms`, `min_ms`, `max_ms` (exact) and
`p50_ms`/`p90_ms`/`p95_ms`/`p99_ms`; size distributions (bytes, pixels) give
`count`, `sum`, `mean`, `min`, `max` (exact) and `p50`/`p90`. Percentiles come
from a log-linear histogram with eight buckets per power of two (within about
6%).

## Viewing reports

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
of [trace privacy and interpretation](navigation-trace.md#trace-privacy-and-interpretation)
apply: stage durations overlap, and `first_paint` excludes presentation.

