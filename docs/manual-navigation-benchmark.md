# Manual navigation benchmark logging

KetupaView's manual trace is opt-in. It writes one schema-v1 JSONL session to
the exact file selected by `--perf-log`; it never writes beside an image or
archive and refuses to overwrite an existing log. Choose a **local** destination
yourself. KetupaView does not inspect mount types or decide whether a destination
is local. Do not use this recorder to collect paths, names, server addresses,
credentials, EXIF, or image/archive bytes; those are not included in the log.

The trace measures user-command receipt through the first **Qt canvas paint**,
image-set through Qt paint, and instrumented navigation stages. Qt painting is
not proof that a compositor or physical display has presented the frame;
native compositor presentation is explicitly **unmeasured**. Filesystem/OS
cache warmth is also unknown; only in-process cache hit/miss evidence is
reported. Windows uses libarchive's native wide-path opener, so OS-level read
and seek counts are unsupported there. Linux aggregates QFile callback counts,
bytes, and waits per archive operation.

## Windows PowerShell

Use a new log filename for every run. In this example, `$exe` is a path you
choose to your installed or packaged `ketupaview.exe`, and `$source` is a local
synthetic test archive that you created yourself. The command supports the
source argument both before and after logging options; this form puts it last.

```powershell
$exe = '<path-to-your-KetupaView-package>\ketupaview.exe'
$logDir = Join-Path $env:LOCALAPPDATA 'KetupaView\Benchmarks'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$log = Join-Path $logDir 'local_zip_cold_01.jsonl' # choose a new name each time
$source = '<path-to-your-generated-local-fixture>\A.zip'
& $exe --perf-log $log --perf-scenario local_zip_cold $source
```

To start without an image, omit `$source`; then use KetupaView's normal Open
Image/Open Folder action. A dialog's browsing time is deliberately outside the
command interval: open command timing begins after the dialog returns. `--help`
and `--perf-help` describe the options. `--perf-scenario` accepts 1–48 ASCII
letters, digits, underscores, or hyphens.

After closing KetupaView, summarize the selected log from a checkout containing
the analyzer. Output names must be new; the analyzer will not overwrite them.

```powershell
python .\tools\summarize_navigation_trace.py $log `
  --csv (Join-Path $logDir 'local_zip_cold_01.csv') `
  --json (Join-Path $logDir 'local_zip_cold_01_summary.json')
```

## Native Linux desktop

Run from a native Linux desktop session (not WSL/offscreen) using a KetupaView
binary/package installed by you. Pick a local log directory and a fresh output
filename. Use your own generated local fixture for an initial validation.

```bash
KETUPAVIEW_BIN='<path-to-your-KetupaView-binary-or-AppImage>'
LOG_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/ketupaview/benchmarks"
mkdir -p "$LOG_DIR"
LOG="$LOG_DIR/local_zip_cold_01.jsonl" # choose a new name each time
SOURCE='<path-to-your-generated-local-fixture>/A.zip'
"$KETUPAVIEW_BIN" --perf-log "$LOG" --perf-scenario local_zip_cold "$SOURCE"
```

After closing KetupaView, produce CSV and JSON summaries:

```bash
python3 tools/summarize_navigation_trace.py "$LOG" \
  --csv "$LOG_DIR/local_zip_cold_01.csv" \
  --json "$LOG_DIR/local_zip_cold_01_summary.json"
```

The analyzer uses only Python's standard library, reads only the selected JSONL,
ignores a malformed/truncated final line while reporting it, and refuses to
overwrite summary outputs.

## Suggested manual sequence

1. **Validate locally first.** Use generated ZIP/CBZ/7z fixtures with small
   known page counts. Keep fixture generation and viewer settings isolated from
   personal libraries.
2. **Cold in-process sample:** start a fresh app process, open fixture A, then
   issue one Next Collection command to fixture B. Label the session
   `local_archive_cold`.
3. **Warm sequence:** keep the same app process open and repeat A→B→A→B at a
   comfortable pace. Use a new log and label `local_archive_warm`.
4. **Repeated input:** while a deliberately slow *synthetic* operation is in
   progress, press Next Collection several times. The log distinguishes an
   accepted command, `ignored_busy`, and a replaced/coalesced pending intent;
   current command semantics are intentionally unchanged.
5. **Page navigation:** open a generated archive and advance/retreat through
   pages. Compare command-to-image-set, command-to-first-Qt-paint, and
   image-set-to-first-Qt-paint separately.
6. **Archive layout:** use generated archives where the natural first image is
   physically early or late, and generated ZIP/CBZ/7z cases. Compare listing,
   reader-open, header-scan, extraction, decode, and (Linux only) QFile I/O
   stages. Do not infer byte-level remote network traffic from QFile callback
   counts.
7. If the initial diagnostic purpose is a user-selected mounted collection,
   **the user may later choose it manually in KetupaView** and label the
   scenario with a neutral string such as `user_selected_archive_cold`. Luna
   must not inspect or access that collection. Do not include host/share names
   in scenario labels. No automatic mount/share discovery is performed.

Restart the app for a new `cold_in_process` sample; revisit targets in the same
process for a `warm_in_process` sample. Neither label means that the OS or
storage-device cache was flushed. The JSONL records `storage_cache_state` as
`unknown`; it does not probe storage. Record any subjective comparison and
platform display mode separately, without adding it to the trace file.

## Reading the output

- Each command has one session-local operation ID, a `command_received` event,
  and one terminal `operation_end` outcome. On shutdown, unfinished work is
  emitted as `incomplete` where possible.
- Successful latency samples only include completed `success` outcomes.
  Boundary, ignored, coalesced/replaced, cancelled, failed, and incomplete
  commands remain separately counted and are not folded into success percentiles.
- Stage spans overlap when asynchronous work overlaps; do not add parent and
  child spans as if sequential. The JSON summary retains a per-operation
  chronological span list, including thread categories.
- `warm_hit_observed` means a cache-hit event was observed for that command;
  it is not a claim about filesystem or storage cache warmth. Otherwise the
  in-process state is reported as `cold_or_miss_observed`.
- `collection_format` is a sanitized category only: `folder`, `zip`, `cbz`,
  `7z`, `image`, or `other`. Candidate ordinals and counts are numeric and do
  not identify a location. `direction` records next/previous where applicable.
- `first_paint` means the first QWidget canvas paint after a successful image
  set. It does not measure compositor scheduling, monitor scan-out, or actual
  user-visible presentation.

Stage events use stable snake-case names (for example `command_received`,
`catalog_enumeration`, `catalog_reuse`, `collection_fingerprint`,
`gui_source_revision`, `worker_queue_wait`, `archive_reader_open`,
`archive_header_scan`, `archive_member_extract`, `linux_qfile_read`,
`zip_index_open`, `zip_member_lookup`, `zip_member_data_read`,
`zip_member_fallback`, `linux_qfile_seek`, `image_decode`, `image_ready`, `scaled_image_scale`,
`archive_total_bytes`, `archive_member_declared_bytes`, `image_pixel_width`,
`image_pixel_height`, `canvas_viewport_width`, `canvas_viewport_height`,
`prefetch_skipped_busy`, `canvas_image_set`, `canvas_paint`, `first_paint`,
`late_stale_callback`, and `gui_event_loop_gap`). Operation age and dimensions
are numeric, without source identifiers. Stage counts and observed
stage-span percentiles are reported separately; overlapping stages must not be
summed as a waterfall.

For ZIP member reads, `zip_member_backend` uses numeric values `1` for indexed
libzip and `2` for libarchive. `zip_member_fallback` uses `1` when a legacy
reference lacks a central-directory index and `2` when libzip cannot decode a
known method supported by libarchive. The compatibility fallback is only
allowed when the normalized member name is unique; identity, revision, size,
encryption, CRC, and corrupt-data failures do not trigger fallback. These events
contain enum values and counts only, never paths or member names.
