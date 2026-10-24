# RAR and CBR support

KetupaView uses the existing libarchive backend for `.rar` and `.cbr` files.
CBR is a RAR archive convention, not a separate decoder. ZIP/CBZ remains on the
optimized libzip index/read path; 7z remains on libarchive. No runtime
dependency, subprocess, or proprietary decoder was added.

## Supported scope

- Ordinary, unencrypted, single-volume RAR3 and RAR5 archives containing
  supported image entries, and CBR archives with the same RAR member model.
- File → Open, direct command-line open, `--archive-index`, `--archive-entry`,
  drag-and-drop, nested/UTF-8 member paths, natural image ordering, page
  navigation, and neighboring folder/archive navigation.
- Existing async loading, prefetch, caches, collection-position persistence,
  decoded-size limits, error recovery, and Qt/KImageFormats/WebP decoders.
- CBR is an Open With candidate. RAR is context-menu-only. Neither integration
  path changes a user's default application.

RAR3/RAR5 parsing and extraction coverage is provided by the libarchive version
bundled in each distribution, not by a KetupaView-specific RAR implementation.
The Windows x64 Debug build and the Linux WSL Debug build were both compiled and
tested. Windows used vcpkg libarchive 3.8.9; Linux used Ubuntu's shared
libarchive 3.7.2-2ubuntu0.9, the same package version as the AppImage baseline.
The full Windows and Linux CTest suites passed. No release package was built, so
these results verify the same library versions but not a staged AppImage or
portable ZIP.

## Limits and security behavior

- Password entry, encrypted image extraction, multipart volumes, RAR creation,
  and metadata editing are not supported. Explicitly encrypted entries are
  omitted from image listings and rejected by reads.
- RAR5's libarchive reader is streaming and does not seek within a member. The
  current viewer reopens the archive and scans to the requested member. In a
  solid archive, libarchive may need to decompress preceding members while
  scanning; cache and neighbor prefetch reduce repeat work but do not provide
  bounded random-access latency.
- The solid fixture verifies a small compressed solid stream before synthetic
  stored image pages. It does not demonstrate fast access to late pages in a
  large solid comic or compatibility with every solid compression variant.
- Only member paths that normalize to safe relative paths and regular,
  non-encrypted files are considered. Listing and read scans are bounded by
  `MaxArchiveEntries`; page listings, entry paths, and uncompressed image bytes
  remain subject to existing limits. Archive identity (size and modification
  time) is checked around member reads so a changed source is rejected.
- Libarchive 3.7.2 does not expose RAR5 per-file encryption markers through
  `archive_entry_is_encrypted()`. KetupaView therefore runs a bounded,
  metadata-only RAR5 header preflight on RAR/CBR inputs across both packaged
  versions. It rejects the archive if it finds encryption metadata, a
  split-volume marker, malformed metadata, or an excessive header count. The
  conservative policy rejects a whole archive if any RAR5 member is encrypted;
  password entry/decryption is not attempted. This scanner never extracts or
  decompresses member data; libarchive remains the only archive reader.
- RAR3 and RAR5 image fixtures exercise stored members. Other compression
  methods depend on the capabilities of the packaged libarchive build and are
  not exhaustively covered here.

## Fixtures and tests

`tests/fixtures/README.md` records the synthetic fixture generator, hashes, and
the BSD-licensed libarchive solid-fixture provenance. The focused
`ketupaview_rar_archive_tests` covers actual PNG decoding, natural order, UTF-8
paths, RAR3/RAR5/CBR routing, encrypted and malformed input, oversized members,
excess header scans, archive changes, solid-RAR scanning, GIF/WebP members, CLI
selection, navigation, cache/prefetch, collection positions, and drag-and-drop.
The original upstream RAR v2 text fixture remains separately tested.

To run the focused test after configuring a supported preset:

```powershell
ctest --test-dir build/agents/rar-cbr-support/windows-debug `
  -R "^ketupaview_rar_archive_tests$" --parallel 1 --output-on-failure
```

```sh
ctest --test-dir build/agents/rar-cbr-support/linux-debug \
  -R '^ketupaview_rar_archive_tests$' --parallel 1 --output-on-failure
```

The test prints diagnostic first/middle/last member-read p50 timings. They are
not CI thresholds. Use the existing navigation trace workflow for interactive
cache, collection-switch and UI timing; do not infer native desktop or network
mount performance from an offscreen/local-disk run.

### Agent performance sample

The focused test measures seven direct member reads per selected first/middle/
last position. These are Debug-build p50s from local storage, not first-paint
times:

| Environment / libarchive | RAR3 stored | RAR5 stored | RAR5 solid fixture | CBR stored |
|---|---:|---:|---:|---:|
| Windows x64, 3.8.9, local NTFS | 0.23 ms | 0.28–0.29 ms | 0.45–0.55 ms | 0.30–0.33 ms |
| WSL Ubuntu 24.04 x86_64, 3.7.2, project tree on NTFS/DrvFS | 4.30–4.38 ms | 5.07–5.18 ms | 5.96–6.07 ms | 6.28–6.71 ms |

All RAR/CBR samples include the bounded metadata preflight. The older Linux
libarchive additionally relies on it to identify encrypted RAR5 metadata. The
higher WSL/DrvFS times are not a native ext4 or network-storage measurement. The
smoke trace recorded 7 RAR and 6 CBR format events, 12 archive listings, 26
member reads, 10 decoded-image cache hits and 17 misses; it also measured
RAR→CBR and CBR→RAR collection readiness at about 47.5/31.6 ms on Windows and
3.7/2.4 ms in WSL. These scripted values are diagnostic only.

The solid fixture has seven upstream compressed text members before its
synthetic stored pages. It demonstrates that the streaming reader can scan a
solid stream and reach image entries; the small sample is not evidence that
late-page navigation will stay fast in a large solid comic. No network-mounted
archive or release AppImage/portable package was available for validation. The
100,001-header cap fixture makes the focused RAR test take about 33 seconds on
WSL/DrvFS; this is a deliberately exhaustive safety test, not an archive-open
latency sample.
