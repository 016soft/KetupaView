# Thumbnail overview: internals

For developers: how the thumbnail overview schedules work, reads archives and
names its cache files, and where the code is. The user view is in
[thumbnail overview](../user/thumbnail-overview.md).

## Scheduling and sources

Thumbnails are made on background threads at low priority, so turning pages
in the main window stays responsive. Each is at most 256 pixels on its longest
edge. Every page is looked up in the disk cache first.

| Source | How a missing thumbnail is made |
| --- | --- |
| Folder | Read the file and decode it at reduced size (for JPEG, the decoder builds the smaller image directly). The thumbnails on screen come first, then about one screen ahead and half a screen behind. |
| ZIP / CBZ | The same, page by page: the ZIP central directory gives direct access to each member, so the archive is not unpacked. |
| 7z / RAR / CBR | The first missing page starts **one pass** over the archive from start to end, which makes every missing thumbnail in archive order (`ketupaview::archive::readImageEntries`). In a solid archive, reaching a member means decompressing everything before it, so asking for each member separately would cost about the square of the page count. One pass decompresses the archive once, keeps one member in memory at a time, and writes nothing to disk except the thumbnails. |

## Disk cache

File names (HMAC-SHA256 of location and revision), the size limit, pruning
and clearing are described once, in the user page's
[disk cache section](../user/thumbnail-overview.md#disk-cache).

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
| Tests | `tests/image/thumbnail_tests.cpp`, `tests/smoke/thumbnail_overview_smoke_tests.cpp` |
