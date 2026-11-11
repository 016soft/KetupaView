# Architecture

KetupaView is a C++20 Qt 6 Widgets application. `src/main.cpp` configures the
application, language and command-line options, then creates `MainWindow`.
`MainWindow` is the composition root: it wires the components together and
owns the single command dispatcher.

```
 main.cpp ─► MainWindow  (composition root + command dispatcher)
                │
   ┌────────────┼──────────────────────┬─────────────────────────┐
   ▼            ▼                      ▼                         ▼
 Window UI    Navigation             Loading & display         Preferences / i18n / platform
                │                      │
                └──────► Core model ◄──┘
        Performance tracing observes all layers (opt-in)
```

## Layers

| Layer | Folder | Responsibility |
| --- | --- | --- |
| Core | `include/ketupaview/core`, `src/core` | Plain models with no widgets: page sequence, sibling navigator, view transform, slideshow order, `ViewerPreferences`, cancellation, natural sort, command table, cache budgets |
| Archive | `include/ketupaview/archive`, `src/archive` | Safe listing and member reads (libzip for ZIP/CBZ, libarchive for 7z/RAR/CBR), password session, RAR5 policy pre-check. No GUI |
| Image | `src/image` | `ImageLoadingController` (async I/O hub, worker pools, request lifecycle), decoder, caches, prefetch, folder/sibling discovery, collection position memory, `ImageCanvas` (display, transform, scaling) with `CanvasMouseController` (mouse actions, pan/window drags, click-to-pause) and `CanvasOverlays` (information and warning boxes) |
| Theme | `src/theme` | Overlay themes: `ViewerTheme` (media controls, notifications, EXIF box, page counter), the built-ins, `theme.ini` parsing and watching |
| Video | `src/video` | Qt Multimedia playback: `VideoPlaybackController` (play/stop, transport, Space to pause, closing an idle player) the `VideoPlayer` interface and `video_module_loader` (loads the separate `ketupaview_video` module on the first video, with a readable message when a host library is missing), and `QtVideoPlayer` inside that module (`QMediaPlayer` + `QVideoSink`, archive members from memory, frame orientation and statistics). Frames are drawn by `ImageCanvas::setVideoFrame()`, so view commands need no video path |
| Navigation | `src/navigation` | Page and collection navigation state machines, collection catalog, slideshow timer. Talks to the UI only through callbacks |
| Window / UI | `src/window`, `src/ui` | Frameless chrome, menus, context menu, overlays, toasts, dialogs, settings store, theme |
| Preferences / i18n | `src/preferences`, `src/i18n` | Preference pages that edit a copy of `ViewerPreferences`; translation catalog installation |
| Platform | `src/platform` | OS integration (XDG files and the Windows registry), show in folder, open as new instance |
| Performance | `src/performance` | Instrumentation bus and the opt-in JSONL trace (`--perf-log`) |

## Design principles

1. **One dispatcher.** Menus, shortcuts, the context menu, mouse bindings, the
   media panel and the slideshow all produce a `ViewerCommand` that ends in
   `MainWindow::dispatchCommand`. Input bindings are just data in
   `ViewerPreferences`.
2. **Nothing blocks the GUI thread.** Listings, revisions, sibling discovery
   and decoding run on worker pools. The GUI first shows a one-page sequence
   and fills in the full list when it arrives.
3. **Latest request wins, every requester is answered.** Generation counters
   mark old results as stale. Stale callbacks are still delivered with
   `current = false`, so no state machine waits forever.
4. **Cooperative cancellation.** A nested, thread-local `CancellationScope`
   stops archive loops, folder scans and decoding (through
   `CancellableReadDevice`) once the user has moved on. A running prefetch for
   the requested page is adopted instead of starting a second decode.
5. **Caches are validated against revisions** (size + mtime, plus a content
   fingerprint for folders), so a changed file never shows stale pixels.
6. **Archives are untrusted input.** Paths are sanitised, counts and sizes are
   capped, and no external decompressors are used.
7. **One source of truth per rule.** Archive extensions (`ArchiveFormat`),
   image extensions (`supportedImageExtensions`), command IDs, languages and
   OS-integration file types are each defined once.
8. **Callbacks instead of back-pointers.** Lower layers receive
   `std::function` callbacks and never include window headers. Pure logic
   (mouse mapping, view transform, slideshow order, settings diffing) is
   testable without a GUI.

## Threading and caches

| Thread / pool | Runs |
| --- | --- |
| GUI | All widgets, navigation state, caches and callbacks |
| Image pool (2) | Foreground decodes |
| Archive listing (2) / folder listing (2) | Listings, with admission control and coalescing |
| General pool (3) | Revisions, fingerprints, sibling discovery |
| Prefetch (1) | Neighbour decodes (at most 2 queued) |
| Trace writer (1) | JSONL output, only with `--perf-log` |

| Cache | Default budget | Key / validation |
| --- | --- | --- |
| Decoded images (`DecodedImageCache`) | 256 MiB | page + orientation + revision + archive limit |
| Scaled images (`ScaledImageProvider`) | 64 MiB | display identity + device-pixel size |
| Listings (`CollectionListingCache`) | 32 MiB, 128 entries | path + kind, validated by revision |
| Reading positions (`CollectionPositionStore`) | on disk | SHA-256(path); page count must match |

The overall budget is split 8:2:1 across the first three caches, or set per
cache in advanced mode in Image Processing preferences.

## Where to start for common tasks

| Task | Files |
| --- | --- |
| Open → decode → display | `src/main_window.cpp`, `src/image/image_loading_controller.cpp`, `src/image/image_decoder.cpp`, `src/image/image_canvas.cpp` |
| Mouse input on the image | `src/image/canvas_mouse_controller.cpp`, `src/image/canvas_mouse_mapping.cpp` |
| Page navigation | `src/navigation/image_page_sequence_controller.cpp`, `src/image/image_collection_state.cpp` |
| Collection navigation | `src/navigation/image_navigation_controller.cpp`, `src/navigation/collection_catalog.cpp`, `src/image/image_source_catalog.cpp` |
| Archives | `src/archive/` (see [formats and archives](formats-and-archives.md)) |
| Menus, chrome, preferences | `src/window/viewer_actions.cpp`, `src/window/window_chrome.cpp`, `src/preferences/preferences_dialog.cpp` |
| Video playback | `src/video/`, `src/window/video_transport_bar.cpp`, `src/preferences/video_preferences_page.cpp` (see [formats and archives](formats-and-archives.md#video-playback-optional)) |
| Themes (look of the overlays) | `src/theme/`, `src/window/media_control_style.cpp` (see [themes](themes.md)) |
| Theme | `src/ui/` (follow the theme invariants in `AGENTS.md`) |
| OS integration | `src/platform/os_integration/` (see [OS integration](os-integration.md)) |
| Translations | `translations/` (see [internationalization](internationalization.md)) |
| Tests | `tests/`, wired in `CMakeLists.txt` |
