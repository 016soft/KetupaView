# Proposed bit7z / 7-Zip archive backend

**Status:** Evaluation proposal only; no implementation or dependency changes.

## Goal

Evaluate [bit7z](https://github.com/rikyoz/bit7z), a C++ wrapper around the
[7-Zip engine](https://www.7-zip.org/), for password-protected **7z, RAR, and
CBR** files. Unlike KetupaView's current libarchive readers, a suitable full
7-Zip engine may support encrypted file contents and encrypted archive headers.

If it meets our compatibility, security, performance, licensing, and packaging
requirements, **bit7z could replace libarchive entirely**. Keep the proven
**libzip** ZIP/CBZ listing, indexed reads, and ZipCrypto/AES password support
unless measurements justify changing them. Note that libarchive currently also
provides a narrow ZIP compression-method fallback, which must be preserved or
replaced before removing libarchive.

## Proposed evaluation

1. **Standalone feasibility spike.** On a separate implementation branch,
   build a minimal bit7z + full 7-Zip reader using the pinned vcpkg registry.
   Test 7z, RAR3, RAR5, and CBR with correct/wrong passwords, encrypted
   headers, and a single image extracted directly into memory. Verify that
   the selected engine includes RAR decoding: limited 7z-only libraries do not.
2. **Small archive adapter.** If viable, implement KetupaView's existing
   `listImages` / `readImageEntry` contract without changing image decoding,
   navigation, or caching. Add a structured `passwordRequired` outcome to
   *listing* as well as reading, because encrypted headers cannot be listed
   before prompting. Reuse the existing session-only password dialog, verified
   password list, retry policy, and opt-out controls.
3. **Regression and safety tests.** Compare with libarchive for ordinary and
   solid archives, natural/Unicode entry ordering, duplicate names, late-page
   reads, changing source files, corrupted archives, and cancellation. Preserve
   path validation, entry-count and decoded-size limits; avoid filesystem
   extraction and uncontrolled buffering. Measure navigation latency and memory.
4. **Packaging and licensing gate.** Verify the full `7z.dll` on Windows and a
   compatible `7z.so` on Linux, including a reproducible **Ubuntu 18.04 /
   GLIBC 2.27** AppImage build and required runtime libraries. Review bit7z's
   MPL-2.0 obligations, 7-Zip's LGPL obligations, and especially the
   **unRAR-restricted RAR decoder sources** for compatibility with KetupaView's
   GPL distribution and corresponding-source requirements before shipping.

## Decision

Do not replace the working libarchive backend during the spike. If the new
backend passes the full existing RAR/7z test matrix, adds reliable password
support, is legally redistributable, and has acceptable performance and
packaging, migrate RAR/CBR/7z to bit7z and remove libarchive and its custom
RAR5 metadata scanner **only after** every remaining libarchive dependency
(including ZIP fallbacks) is accounted for. Otherwise retain libarchive and
reconsider a narrower encrypted-only solution.

**CI scope:** Windows and the existing **Ubuntu 18.04** Linux flows; do not
modify the Ubuntu 24.04 workflow for this evaluation.
