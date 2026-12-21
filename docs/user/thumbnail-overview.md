# Thumbnail overview

For users: the thumbnail window, how thumbnails are made, and the disk cache
with its preferences.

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

- Thumbnails are made in the background at low priority, so turning pages in
  the main window stays responsive. Each is at most 256 pixels on its longest
  edge.
- Folders and ZIP/CBZ archives are read page by page, starting with the
  thumbnails on screen.
- A 7z, RAR or CBR archive is read in **one pass** from start to end, which
  makes every missing thumbnail in archive order. The archive is not unpacked
  to disk; only the thumbnails are written.
- The disk cache is what makes the second opening fast, especially for solid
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

Scheduling, the archive pass and the code are described in the
[developer page](../developer/thumbnails.md).
