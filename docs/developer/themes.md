# Theme code

For developers: where the overlay themes are implemented and how to add a
themable property. The `theme.ini` keys themselves are documented for users in
[themes](../user/themes.md). The Dark/Light *Appearance* of the window is
separate; its rules are the Qt Widgets theme invariants in
[AGENTS.md](../../AGENTS.md#qt-widgets-theme-invariants).

## Files

| File | Role |
| --- | --- |
| `src/theme/viewer_theme.{h,cpp}` | Theme values per part and the built-in themes |
| `src/theme/theme_keys.{h,cpp}` | The key table: every `theme.ini` key with its parser and formatter |
| `src/theme/theme_file.{h,cpp}` | Reading and parsing `theme.ini`, and the template generated from the key table |
| `src/theme/theme_store.{h,cpp}` | Loads and watches the file for `MainWindow` |
| `src/theme/notification_style.{h,cpp}` | Notification style sheets and placement |
| `src/media_controls/media_control_style.{h,cpp}` | Media control style sheets and icons |
| `src/preferences/theme_selector.{h,cpp}` | The theme row on the View page |

`MainWindow::applyTheme()` hands each part its section: `MediaControlPanel`,
`ToastNotification`, `LoadingIndicator`, and `WindowStatusDisplay` (counter,
plus the EXIF box through `ImageCanvas`).

## Adding a themable property

A new themable property needs a field in its part of `ViewerTheme`, an entry
in the key table (which also adds it to the template), and its use in the
widget that draws it. `ketupaview_theme_tests` checks that the template
round-trips the default theme; set `KETUPAVIEW_TEST_SCREENSHOT_DIR` to save a
picture of each built-in theme.
