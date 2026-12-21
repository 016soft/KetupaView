# Architecture

For developers: the layers, design principles, threads and caches, and which
files to open for a common task.

KetupaView is a C++20 Qt 6 Widgets application. `src/app/main.cpp` starts the
application through `ApplicationBootstrap` (`src/app`: Qt style, image limits,
settings root, log and language), reads the command line and creates
`MainWindow`. `MainWindow` is the composition root: it wires the components
together and forwards Qt events; viewer commands run in
`ViewerCommandDispatcher` (`src/commands/viewer_command_dispatcher.*`), page and
collection steps in `NavigationCommands` (`src/navigation`). The
open → load → display flow and the current source's state live in
`SourceSession` (`src/navigation/source_session.*`), which reaches the widgets
and dialogs through callbacks. After the event loop ends, `main()` stops the
background work with a deadline and, if a read is blocked in the operating
system, exits without running the destructors that would wait for it.

```
 main.cpp ─► MainWindow  (composition root)
                │  ├─► ViewerCommandDispatcher ─► NavigationCommands
                │  └─► SourceSession  (open, load, display, delete, close)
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
| Core | `src/core` | Plain models with no widgets: page sequence, sibling navigator, view transform, slideshow order, `ViewerPreferences`, cancellation, natural sort, command table, cache budgets |
| Archive | `src/archive` | Safe listing and member reads (libzip for ZIP/CBZ, libarchive for 7z/RAR/CBR), password session, RAR5 policy pre-check. No GUI |
| Image | `src/image` | `ImageLoadingController` (decoded cache, prefetch, shutdown; wires the loaders) with `ForegroundImageLoader` (the requested page: generations, the bounded decode queue, adopted prefetches, cache-hit verification, the image wait) and `ListingService` (folder and archive listings, revisions, sibling discovery, open targets) and the injectable `ImageLoadingFileOperations`; `PageFormats` (which suffixes are pages, images plus videos while video is on); decoder; caches; reading positions (`CollectionPositionStore`, written in the background by `CollectionPositionWriter`); `ImageCanvas` (display, transform, scaling) with `CanvasMouseController` (mouse actions, pan/window drags, click-to-pause) and `CanvasOverlays` (information and warning boxes) |
| Theme | `src/theme` | `application_theme` (the Dark/Light application palette, the only appearance path); overlay themes: `ViewerTheme` (media controls, notifications, EXIF box, page counter), the built-ins, the `theme.ini` key table (`theme_keys`), parsing and watching |
| Video | `src/video` | Qt Multimedia playback: `VideoPlaybackController` (play/stop, transport, Space to pause, closing an idle player) the `VideoPlayer` interface and `video_module_loader` (loads the separate `ketupaview_video` module on the first video, with a readable message when a host library is missing), and `QtVideoPlayer` inside that module (`QMediaPlayer` + `QVideoSink`, archive members from memory or, above 256 MiB, from an extracted temporary file; frame orientation and statistics). Frames are drawn by `ImageCanvas::setVideoFrame()`, so view commands need no video path |
| Thumbnails | `src/thumbnails` | The thumbnail overview: `ThumbnailOverview` (what `MainWindow` talks to), its window and model, `ThumbnailGenerator` (thumbnails on background threads, one pass over 7z/RAR archives) and `ThumbnailDiskCache` |
| Navigation | `src/navigation` | Page and collection navigation state machines, `NavigationCommands`, collection catalog, slideshow timer, `SourceSession` (the open source and what the empty view shows) and `PageStepScheduler`. Talks to the UI only through callbacks |
| Commands | `src/commands` | `ViewerCommandDispatcher`, the menu actions, the context menu and the command trace |
| Window | `src/window` | The main window's shell: frameless chrome and title bar, menu bar auto-hide (`MenuBarAutoHide`), Windows Snap, status display, window title text, memory release when minimized |
| Dialogs | `src/dialogs` | About, archive password, open file/folder, and the dialog helpers `MainWindow` uses |
| Media controls | `src/media_controls` | The media control panel, its style, the video transport bar |
| Overlays | `src/overlays` | Toast notifications and the loading indicator |
| Preferences / i18n | `src/preferences`, `src/i18n` | `PreferencesDialog` and one page component per tab (`GeneralPreferencesPage`, `ViewPreferencesPage`, ...), each showing and applying its part of a copy of `ViewerPreferences`; translation catalog installation |
| Application | `src/app` | `main.cpp`, `MainWindow` (wires the components), `ApplicationBootstrap` (start-up shared with the smoke-test executable), the settings store, the package self-check (`startup_smoke_test.cpp`) |
| Platform | `src/platform` | OS integration (XDG files and the Windows registry), show in folder, open as new instance |
| Performance | `src/performance` | Instrumentation bus and the opt-in JSONL trace (`--perf-log`) |

## Design principles

1. **One dispatcher.** Menus, shortcuts, the context menu, mouse bindings, the
   media panel and the slideshow all produce a `ViewerCommand` that ends in
   `ViewerCommandDispatcher::dispatch`. Input bindings are just data in
   `ViewerPreferences`.
2. **Nothing blocks the GUI thread.** Listings, revisions, sibling discovery,
   resolving a path to open, decoding and writing reading positions run on
   worker threads. A cached page is shown at once and its revision is checked
   in the background; a changed source is loaded again and its requester
   called a second time. The GUI first shows a one-page sequence and fills in
   the full list when it arrives. Debug builds fail when a loader file
   operation runs on the GUI thread (`withWorkerThreadChecks`).
3. **Latest request wins, every requester is answered.** Generation counters
   mark old results as stale. Stale callbacks are still delivered with
   `current = false`, so no state machine waits forever.
4. **Cooperative cancellation.** A nested, thread-local `CancellationScope`
   stops archive loops, folder scans and decoding (through
   `CancellableReadDevice`) once the user has moved on. A running prefetch for
   the requested page is adopted instead of starting a second decode.
   `ImagePrefetcher` keeps a window of pages around the current one (more in
   the reading direction, bounded by a share of the decoded cache); moving
   within it keeps its jobs, leaving it cancels them.
5. **Decode for the view, sharpen on demand.** Still images may be decoded at
   the window's size (`DisplayDecodeTarget`, `ReducedImageRead`); the cache
   and `ImageCanvas` keep the full size, and the canvas asks
   `SharperImageLoader` for more pixels when zoomed in or copied
   (`ReducedImageTracker`).
6. **Fast page turning loads only where it stops.** `PageStepScheduler`
   (in `SourceSession`) holds back the loads of page steps that come in
   quick succession, unless the page is decoded already, and loads the last one when
   the steps pause.
7. **Caches are validated against revisions** (size + mtime, plus a content
   fingerprint for folders), so a changed file never shows stale pixels.
   Cached listings also record the page formats they were made with.
8. **Archives are untrusted input.** Paths are sanitised, counts and sizes are
   capped, and no external decompressors are used.
9. **One source of truth per rule.** Archive extensions (`ArchiveFormat`),
   image extensions (`imageFileExtensions`), video extensions
   (`videoFileExtensions`), command IDs, languages and OS-integration file
   types are each defined once. Whether videos are pages is not a global: it
   travels as `PageFormats` from the video preference to every listing and
   decode.
10. **Callbacks instead of back-pointers.** Lower layers receive
   `std::function` callbacks and never include window headers. Pure logic
   (mouse mapping, view transform, slideshow order, settings diffing) is
   testable without a GUI.

## Threading and caches

| Thread / pool | Runs |
| --- | --- |
| GUI | All widgets, navigation state, caches and callbacks |
| Image pool (2) | Foreground decodes, and source revisions on a cache miss |
| Archive listing (2) / folder listing (2) | Listings, with admission control and coalescing (`ListingService`) |
| General pool (3) | Revisions, fingerprints, sibling discovery, open targets, cache-hit verification |
| Prefetch (1) | Neighbour decodes (at most 2 queued) |
| Position writer (1) | Reading positions: writes, pruning, migration, counting, clearing |
| Thumbnails (2 + 1 + 1) | Overview thumbnails at low priority: page decodes, one 7z/RAR archive pass, disk cache pruning, counting and clearing |
| Trace writer (1) | JSONL output, only with `--perf-log` |

| Cache | Default budget | Key / validation |
| --- | --- | --- |
| Decoded images (`DecodedImageCache`) | 256 MiB | page + orientation + archive limit; the entry records its source revision, checked in the background on a hit |
| Scaled images (`ScaledImageProvider`) | 64 MiB | display identity + device-pixel size |
| Listings (`CollectionListingCache`) | 32 MiB, 128 entries | path + kind, validated by revision and page-format revision |
| Thumbnails (`ThumbnailDiskCache`) | on disk, 512 MiB, kept or cleared on close | HMAC-SHA256(path + revision) under the per-installation key; least recently used removed past the limit |
| Overview thumbnails (`ThumbnailListModel`) | 96 MiB | row of the open overview |
| Reading positions (`CollectionPositionStore`) | on disk, unlimited by default | HMAC-SHA256(path) under a per-installation key; no path stored; page count must match |

The overall budget is split 8:2:1 across the first three caches, or set per
cache in advanced mode in Image Processing preferences.

## Where to start for common tasks

| Task | Files |
| --- | --- |
| Open → decode → display | `src/navigation/source_session.cpp`, `src/image/image_loading_controller.cpp`, `src/image/foreground_image_loader.cpp`, `src/image/listing_service.cpp`, `src/image/image_decoder.cpp`, `src/image/image_canvas.cpp` |
| Reading positions | `src/image/collection_position_store.cpp`, `src/image/collection_position_writer.cpp`, `src/preferences/remembered_positions_controls.cpp` |
| Thumbnail overview | `src/thumbnails/` (see [thumbnail overview internals](thumbnails.md)) |
| Mouse input on the image | `src/image/canvas_mouse_controller.cpp`, `src/image/canvas_mouse_mapping.cpp` |
| Viewer commands | `src/commands/viewer_command_dispatcher.cpp`, `src/navigation/navigation_commands.cpp` |
| Page navigation | `src/navigation/image_page_sequence_controller.cpp`, `src/image/image_collection_state.cpp` |
| Collection navigation | `src/navigation/image_navigation_controller.cpp`, `src/navigation/collection_catalog.cpp`, `src/image/image_source_catalog.cpp` |
| Archives | `src/archive/` (see [formats and archives](formats-and-archives.md)) |
| Menus, chrome, preferences | `src/commands/viewer_actions.cpp`, `src/window/window_chrome.cpp`, `src/window/menu_bar_auto_hide.cpp` (when the auto-hidden menu bar appears and hides), `src/preferences/preferences_dialog.cpp` (pages, OK/Cancel, sizing); one `*_page.cpp` per Preferences page, such as `general_preferences_page.cpp` and `view_preferences_page.cpp` |
| Windows Open with and context menus | `src/platform/os_integration/windows_integration.cpp` (inspect/apply), `windows_context_menu.cpp`, `windows_portable_association.cpp`, `windows_registration_owner.cpp`, `windows_registry.cpp` (see [OS integration internals](os-integration.md)) |
| Video playback | `src/video/`, `src/media_controls/video_transport_bar.cpp`, `src/preferences/video_preferences_page.cpp` (see [formats and archives](formats-and-archives.md#video-playback)) |
| Themes (look of the overlays) | `src/theme/`, `src/media_controls/media_control_style.cpp` (see [theme code](themes.md)) |
| Application appearance | `src/theme/application_theme.cpp` (follow the theme invariants in `AGENTS.md`) |
| OS integration | `src/platform/os_integration/` (see [OS integration internals](os-integration.md)) |
| Translations | `translations/` (see [translations](translations.md)) |
| Tests | `tests/`, wired in `cmake/KetupaViewTests.cmake`; smoke scenarios in `tests/smoke/` (`MainWindowSmokeTests`, run by `ketupaview_smoke_tests`) |
| Build layout | `CMakeLists.txt` (libraries and executables), `cmake/KetupaViewTests.cmake`, `cmake/KetupaViewInstall.cmake` (Linux install rules) |
