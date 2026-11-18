# Themes

A theme sets the look of everything KetupaView draws over the image:

- the media controls (open, previous/next, zoom, rotate, the image slider and,
  for videos, the video row);
- notifications and the loading indicator;
- the EXIF information box;
- the compact page counter shown while the status bar hides.

A theme only changes appearance and placement. Every theme has the same
buttons, shortcuts and behavior. The window itself (menus, title and status
bars, Preferences) keeps following the Dark/Light **Appearance**.

Choose a theme in **Preferences → View → Theme**. The opacity settings still
apply on top of any theme: *Media control opacity* and *Notification opacity*
on the Media Controls page, and *Image overlay opacity* (EXIF box and counter)
on the View page. Where and whether the EXIF box and counter appear also stay
View preferences.

## Built-in themes

| Id | Name | Look |
| --- | --- | --- |
| `compact` | Compact | Small, flat and square-cornered controls close to the bottom edge (default) |
| `plain-black` | Plain black | The original dark pill with black outlines, and the original dark notifications |
| `light` | Light | Light grey controls and notifications with dark icons and text |
| `glass` | Glass | Translucent white controls and translucent notifications |
| `ocean` | Ocean | Dark blue with a blue accent, including the EXIF box and counter |

Unless a theme sets their colors, the EXIF box and counter follow Dark/Light.
In every built-in theme the image slider and, while a video plays, the video
seek bar each have a row across the whole panel for finer seeking; set
`controls.full-width-sliders = no` to put the image slider back between the
button groups.

## theme.ini

Custom themes live in `theme.ini` next to the KetupaView settings file.
**Edit theme file** next to the theme list creates it with instructions and
every key commented out, then opens it. Saved changes apply to open windows
right away. **Reload** refreshes the list in Preferences.

```ini
# Move the default controls to the top and color the notifications.
[compact]
controls.position = top-center
notification.background = #1e3a5f

# A new theme based on Ocean.
[big-ocean]
name = Big ocean
base = ocean
controls.height = 100
controls.primary-button-size = 52
controls.primary-icon-size = 34
notification.position = top-left
information.background = rgba(13, 29, 50, 230)
counter.text-color = #f6ad55
```

- Each `[section]` is a theme. Section names use lowercase letters, digits,
  `-` and `_`.
- A section named after a built-in theme adjusts that theme. Any other name
  adds a theme, starting from `base` (default `compact`), and is listed under
  `name`.
- Only the keys you set change. Comments go on their own line, starting with
  `#` or `;`.
- Colors: `#rrggbb`, `rgb(r, g, b)`, `rgba(r, g, b, a)` with `a` as 0–255 or a
  percentage, or a color name such as `transparent`. EXIF box and counter
  colors also take `auto`, which follows Dark/Light.
- Unknown keys and invalid values are ignored and listed under the theme list,
  so a typo never breaks the window. A theme selected in Preferences but
  missing from the file falls back to Compact.

### Keys

| Part | Keys |
| --- | --- |
| Media controls: placement | `controls.position` (`bottom-center`, `bottom-left`, `bottom-right`, `top-center`, `top-left`, `top-right`), `controls.edge-margin`, `controls.vertical-inset`, `controls.avoid-window-bars` (`yes`/`no`), `controls.max-width` |
| Media controls: panel | `controls.height`, `controls.video-row-height`, `controls.background`, `controls.border-color`, `controls.border-width`, `controls.corner-radius` (number or `round`), `controls.padding-x`, `controls.padding-y`, `controls.spacing`, `controls.row-spacing`, `controls.separators` (`yes`/`no`), `controls.separator-color`, `controls.separator-height` |
| Media controls: buttons | `controls.primary-button-size`, `controls.primary-icon-size`, `controls.button-size`, `controls.icon-size`, `controls.button-spacing`, `controls.button-radius`, `controls.button-border-width`, `controls.button-background`, `controls.button-border-color`, `controls.button-hover-background`, `controls.button-hover-border-color`, `controls.button-pressed-background`, `controls.icon-color`, `controls.text-color` |
| Media controls: sliders | `controls.full-width-sliders` (default `yes`: the image slider and the video seek bar each get a row across the whole panel; `no`: the slider sits between the button groups), `controls.slider-height`, `controls.slider-min-width`, `controls.slider-max-width`, `controls.groove-height`, `controls.handle-size`, `controls.groove-color`, `controls.fill-color`, `controls.handle-color`, `controls.handle-border-color` |
| Notifications and loading indicator | `notification.position` (`top-left`, `top-center`, `top-right`), `notification.edge-inset`, `notification.max-width`, `notification.background`, `notification.border-color`, `notification.border-width`, `notification.corner-radius`, `notification.padding-x`, `notification.padding-y`, `notification.text-color`, `notification.detail-text-color`, `notification.spinner-color` |
| EXIF information box | `information.background`, `information.text-color`, `information.shadow-color`, `information.corner-radius`, `information.padding-x`, `information.padding-y`, `information.margin` |
| Compact page counter | `counter.background`, `counter.text-color`, `counter.corner-radius`, `counter.padding-x`, `counter.padding-y`, `counter.margin` |

The loading indicator shares the notification look and stacks below a visible
notification. The panel is never made shorter than its buttons need, whatever
`controls.height` says.

When the menu bar auto-hides, the title, menu and status bars are drawn over
the image. By default (`controls.avoid-window-bars = yes`) the media controls
keep clear of them: `controls.vertical-inset` is measured from the top of the
status bar for bottom positions, and from below the title and menu bars for
top positions. That space is kept even while the bars are hidden, so the
controls do not jump. Set `controls.avoid-window-bars = no` to measure from
the edge of the image area instead, for example to place the controls lower.

## For developers

| File | Role |
| --- | --- |
| `src/theme/viewer_theme.{h,cpp}` | Theme values per part and the built-in themes |
| `src/theme/theme_keys.{h,cpp}` | The key table: every `theme.ini` key with its parser and formatter |
| `src/theme/theme_file.{h,cpp}` | Reading and parsing `theme.ini`, and the template generated from the key table |
| `src/theme/theme_store.{h,cpp}` | Loads and watches the file for `MainWindow` |
| `src/theme/notification_style.{h,cpp}` | Notification style sheets and placement |
| `src/window/media_control_style.{h,cpp}` | Media control style sheets and icons |
| `src/preferences/theme_selector.{h,cpp}` | The theme row on the View page |

`MainWindow::applyTheme()` hands each part its section: `MediaControlPanel`,
`ToastNotification`, `LoadingIndicator`, and `WindowStatusDisplay` (counter,
plus the EXIF box through `ImageCanvas`).

A new themable property needs a field in its part of `ViewerTheme`, an entry
in the key table (which also adds it to the template), and its use in the
widget that draws it. `ketupaview_theme_tests` checks that the template
round-trips the default theme; set `KETUPAVIEW_TEST_SCREENSHOT_DIR` to save a
picture of each built-in theme.
