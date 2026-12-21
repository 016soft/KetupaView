# Logs and performance diagnostics

For users: where KetupaView writes its log, how to make it more detailed, and
the opt-in performance report to attach to a bug report about slow folders,
archives or page turns.

## The application log

KetupaView writes `KetupaView.log` next to its settings file
(`KetupaView.ini`):

| System | Usual folder |
| --- | --- |
| Linux | `~/.config/KetupaView/` |
| Windows | `%APPDATA%\KetupaView\` |

**Preferences → Diagnostics** shows the exact location, opens its folder, and
sets the level and rotation. The same values are stored in the `[logging]`
group of the INI file:

```ini
[logging]
enabled=true
level=info            ; error, warning, info or debug
maxFileSizeMiB=4      ; 1-64; rotate before the file grows beyond this
backupCount=3         ; 0-20 older files: KetupaView.log.1 (newest) ... .3
performanceDiagnostics=false  ; opt-in performance report, see below
```

- Invalid values fall back to these defaults. Changes in Preferences apply
  immediately.
- Every line has a millisecond timestamp, level, process and thread id and
  category, and is flushed at once, so the last line before a hang shows the
  last step that completed.
- The log is always in English.

### Video problems

For video the log records:

- the container and size of each video started (never its name);
- the codecs, resolution and frame rate Qt Multimedia reports;
- the first frame's pixel format and whether it arrived in GPU memory;
- frame statistics every few seconds (frames received, shown and dropped,
  conversion time);
- every video error shown to you.

Qt's own `qt.multimedia.ffmpeg` messages are logged as well;
`QT_LOGGING_RULES="qt.multimedia.*=true"` and `QT_FFMPEG_DEBUG=1` add more
detail.

## Performance diagnostics

For slow folders, archives or page turns, turn on **Preferences →
Diagnostics → Performance diagnostics** (off by default).

**What it measures.** While KetupaView runs it measures, in memory, how long
each command takes from the key press or click to the first paint, and every
loading step in between (listing, archive reads, decoding, scaling, painting)
per thread. It also records what the session worked with:

- the type and size of each archive (grouped as under 100 MiB, up to 1 GiB,
  up to 4 GiB, larger);
- the type and size of each decoded or displayed image (JPEG, PNG, WebP, ...;
  width, height, file size; grouped by megapixels);
- folder and archive changes, grouped by format and by whether the in-process
  caches were cold or warm.

**When it is written.** Nothing is written while it runs. When KetupaView
closes, or when the option is turned off, one JSON report is written to the
`diagnostics` folder beside the settings file
(`performance-<date>-<time>.json`); the newest 20 are kept. A session without
any command writes no report, and a crash loses the measurements.

**Privacy.** The report holds only command and stage names, file type
categories, counts, sizes and timings, never file, member or folder names or
paths.

**Viewing it.** Open the
[online report viewer](https://ketupaview.com/tools/performance-report-viewer.html)
(or `tools/performance_report_viewer.html` from the source tree) in a browser
and drop reports on it. It shows, per command, archive, image type and
pipeline step, the count, sum, average, minimum, maximum and percentiles. It
runs in the browser and uploads nothing. The report format is described in
the [developer documentation](../developer/benchmarking/diagnostics-report.md).
