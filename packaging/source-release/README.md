# Corresponding-source input bundle

The source-release script takes a committed, clean KetupaView revision and a
directory of pinned third-party source archives. It records SHA-256 for every
input, exports the project with `git archive` (never `.git`, ignored build
trees, or the parent research workspace), and produces a source archive plus a
manifest. It does not fetch changing upstream branches or publish tags.

The input directory must contain the exact source code, patches, build
configuration, and component notices needed for the target binary. At minimum,
review the actual package inventory and include the exact Qt source release and
build modifications, libarchive, libwebp, compression libraries, all other
bundled linked libraries as required, and the AppImage runtime plus its static
components for Linux. KetupaView's current supported builds require Qt 6.12 or
newer; use [`../README.md`](../README.md) for the verified release versions and
inspect the exact package being matched. Older artifact inspections recorded in
[`../../THIRD_PARTY.md`](../../THIRD_PARTY.md) are not a substitute for matching
the target binary. Include source packages, not just URLs.

A video-enabled binary adds libmpv, FFmpeg and every codec and support
library compiled into or shipped beside them. For a GPL build of libmpv (for
example the shinchiro Windows builds, which also contain x264, x265, SVT-AV1
and aom), the bundle must contain the exact sources and build scripts of that
binary, identified by `build_identity` in `packaging/video-runtime.lock`, not
just the upstream mpv release. Until the inputs are pinned and those sources
are collected, video-enabled binaries are **blocked** for distribution; the
codec patent review (H.264, HEVC, AAC and others) is a separate blocker that
source completeness does not settle.

An optional compliance-review file must be a human review of these exact source
inputs and redistribution terms, and contain `REVIEW-STATUS: APPROVED`. The
script otherwise marks the archive `BLOCKED`. It cannot determine legal source
completeness automatically. Do not approve the current configurations: Qt
sources/license files and several runtime redistribution details remain
unresolved.

The source archive is made available as a separate asset beside the exact
binary release (GPLv3 Section 6(d)); upload the source archive, its manifest,
the binary and a final artifact-hash release manifest together on one immutable
release page. Keep that source archive available for as long as the binary is
offered. Create a new source archive for each commit; never point a release at
the moving `main` branch.
