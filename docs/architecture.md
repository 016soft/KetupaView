# Architecture map

KetupaView is a C++20 Qt Widgets application. `src/main.cpp` configures the
application, language, and command-line options, then creates `MainWindow`.
`MainWindow` wires the UI, preferences, loading, navigation, and display
components together.

## Components and ownership

- **Window UI — `src/window/` and `src/platform/`**: `WindowChrome` owns the
  custom title/menu chrome and visibility behavior; `FramelessWindowController`
  handles window movement and resizing. `TitleBarButton` paints its glyphs.
  `ViewerActions` builds menus, shortcuts, and context menus, while
  `WindowStatusDisplay` formats the status bar, compact counter, and image
  information. `WindowsSnapController` contains Windows-specific window
  integration.
- **Image loading and display — `src/image/`**: `ImageLoadingController` runs
  image decoding, archive/folder listings, and prefetch on worker pools. It
  coordinates source-revision-aware cache validation and decode generations,
  and owns bounded request queues and the decoded-image cache. `ImageCanvas`
  renders the image and view transform, owns the scaled-image cache, and paints
  warning/information overlays. Animation, drop handling, decoding, and source
  discovery are separate components in this directory.
- **Navigation — `src/navigation/`**: `ImageNavigationController` owns sibling
  collection discovery state, candidate traversal, and collection commits.
  `ImagePageSequenceController` owns the current page sequence, asynchronous
  page-list readiness, and pending page intents. `SlideshowController` owns
  slideshow timing and order.
- **Collection state — `src/image/image_collection_state.*`**:
  `ImageCollectionState` owns remembered page positions and the bounded,
  revision-aware `CollectionListingCache`, shared by collection and page
  navigation.
- **Archives — `src/archive/`**: ZIP/CBZ listings and indexed member reads use
  libzip; selected compatibility cases fall back to libarchive. 7z, RAR and CBR
  use libarchive. `libarchive_file_reader.*` preserves Windows wide-path opening
  and Linux QFile callbacks. A shared extension classifier is used by CLI,
  source-open dispatch, sibling discovery and trace format IDs; the ZIP-specific
  backend remains ZIP/CBZ-only. A bounded RAR5 metadata preflight enforces the
  encryption and single-volume policy across libarchive versions; libarchive
  still performs all listing and extraction. The build can select a stub only in an explicitly
  feature-reduced configuration; full-feature configurations require archive
  support.
- **Preferences and language — `src/preferences/`, `src/core/`, and `src/i18n/`**:
  preference widgets are separate from persisted preference values. The
  application-lifetime `ApplicationLanguageManager` installs the selected Qt
  translation catalogs.
- **Performance tracing — `src/performance/`**: optional operation/stage
  instrumentation and the opt-in JSONL trace session/writer. The offline
  summarizer is `tools/summarize_navigation_trace.py`.
- **OS integration — `src/platform/os_integration/`**: `IntegrationManager`
  inspects actual package/filesystem or registry state; Linux writes owned XDG
  desktop/service-menu/script files atomically, and Windows writes per-user
  Open With/capability and legacy-verb records. Preferences stages changes
  until OK. Package metadata and user-owned optional actions are distinct. The
  canonical MIME/context catalog is `packaging/integration/file-types.json`;
  generated file associations never set a default application. See the [OS
  integration developer record](os-integration-developer.md) for blocked and
  unverified platform gates.
- **Core — `src/core/` and `include/ketupaview/core/`**: image sequences,
  collection ordering, transforms, commands, preferences, and cache budgets.

## Common work paths

- Open, decode, and display an image: `src/main_window.cpp`,
  `src/image/image_loading_controller.cpp`, `src/image/image_decoder.cpp`, and
  `src/image/image_canvas.cpp`.
- Sibling discovery and collection navigation:
  `src/image/image_source_catalog.cpp` and
  `src/navigation/image_navigation_controller.cpp`.
- Page navigation and listing readiness:
  `src/navigation/image_page_sequence_controller.cpp` and
  `src/image/image_collection_state.cpp`.
- ZIP/CBZ/7z/RAR/CBR listing and member reads: `src/archive/`.
- Menus, window chrome, and preferences:
  `src/window/viewer_actions.cpp`, `src/window/window_chrome.cpp`, and
  `src/preferences/preferences_dialog.cpp`.
- Image format discovery and aliases: `src/image/image_decoder.cpp`.
- Translation resources and extraction configuration: `translations/` and
  `CMakeLists.txt`.
- Smoke tests and CTest target wiring: `tests/smoke/` and `CMakeLists.txt`.
