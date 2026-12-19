# Thumbnail overview

**Navigate → Thumbnails…** (default shortcut **T**, also in the context menu)
opens a separate window with a grid of thumbnails of the current folder's or
archive's pages. It never includes the previous or next folder or archive.

- Clicking a thumbnail, or pressing Enter on the selected one, shows that page
  in the main window. The window stays open and keeps the page shown in the
  main window selected.
- Esc closes the window. Work for a closed window stops; the thumbnails made
  so far stay in the disk cache.
- Video pages get a video placeholder and are never decoded. Pages that cannot
  be read show a warning icon.

## How thumbnails are made

Thumbnails are made on background threads at low priority, so turning pages
in the main window stays responsive. Each is at most 256 pixels on its longest
edge. Every page is looked up in the disk cache first.

| Source | How a missing thumbnail is made |
| --- | --- |
| Folder | Read the file and decode it at reduced size (for JPEG, the decoder builds the smaller image directly). The thumbnails on screen come first, then about one screen ahead and half a screen behind. |
| ZIP / CBZ | The same, page by page: the ZIP central directory gives direct access to each member, so the archive is not unpacked. |
| 7z / RAR / CBR | The first missing page starts **one pass** over the archive from start to end, which makes every missing thumbnail in archive order (`ketupaview::archive::readImageEntries`). In a solid archive, reaching a member means decompressing everything before it, so asking for each member separately would cost about the square of the page count. One pass decompresses the archive once, keeps one member in memory at a time, and writes nothing to disk except the thumbnails. |

The disk cache is what makes the second opening fast, especially for solid
archives: then nothing is decompressed at all.

## Disk cache

The thumbnails are stored in a `thumbnails` directory beside the settings
file, one small file per page (JPEG, or PNG when the page has transparency).

- **Names:** like the remembered reading positions, each file name is an
  HMAC-SHA256 of the page's location and revision under the per-installation
  key, so the directory does not list which files were viewed. The thumbnails
  themselves still show the pages.
- **Revisions:** the name includes the size and modification time of the file,
  or of the archive for an archive member. A changed file gets a new thumbnail;
  the old one is never read again and ages out.
- **Preferences → Thumbnails:**
  - **Keep thumbnails → Until the cache limit is reached** (default,
    `General/thumbnailCache=keep`). When the cache grows past its limit
    (`General/thumbnailCacheLimitMiB`, default 512 MiB), the thumbnails used
    longest ago are removed, after every 64 new thumbnails and when an archive
    pass ends.
  - **Until KetupaView closes** (`clear-on-close`). The cache is emptied when
    KetupaView exits. Leftovers of a session that crashed are removed at the
    next start. The limit applies meanwhile.
  - The page shows the location and how much the cache holds, and **Clear
    thumbnails** empties it.
- Only files named like thumbnails are ever removed. Several KetupaView
  windows can share the cache; files are written atomically. If one window
  clears the cache on close, another open window makes its thumbnails again.

## Code

| Part | File |
| --- | --- |
| Main-window facing controller (window, generator, cache settings, clearing on shutdown) | `src/thumbnails/thumbnail_overview.cpp` |
| Scheduling, decoding, archive pass, pruning | `src/thumbnails/thumbnail_generator.cpp` |
| Disk cache | `src/thumbnails/thumbnail_disk_cache.cpp` |
| Rows, in-memory thumbnails (96 MiB), placeholders | `src/thumbnails/thumbnail_list_model.cpp` |
| Window, visible rows, click and keys | `src/thumbnails/thumbnail_overview_window.cpp` |
| One-pass member reading | `src/archive/libarchive_member_pass.cpp` |
| Preferences page | `src/preferences/thumbnails_preferences_page.cpp` |
| Tests | `tests/thumbnail_tests.cpp`, `tests/smoke/thumbnail_overview_smoke_tests.cpp` |
