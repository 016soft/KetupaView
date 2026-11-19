#pragma once

namespace ketupaview::app {

// Makes freed image buffers go back to the operating system.
//
// glibc serves allocations from 128 KiB on with their own mmap, but after the
// first such block is freed it raises that threshold to the block's size (up
// to 32 MiB). Decoded pages (4-20 MB) are then carved out of the per-thread
// malloc arenas of the decode threads, and when the image caches evict them
// the arenas keep the space: performance diagnostics measured ~450 MB of
// free heap held by a 1 GB cache budget. A fixed threshold keeps every buffer
// of at least ProcessHeapMmapThresholdBytes in its own mapping, which free()
// unmaps at once. The cost is fresh, zeroed pages per decode (a few ms for a
// 20 MB image), small next to the decode itself.
//
// Call first in main(), before threads start. A threshold the user set with
// MALLOC_MMAP_THRESHOLD_ or GLIBC_TUNABLES is left alone. No-op off glibc:
// the Windows heap already hands large blocks straight to VirtualAlloc.
void configureProcessHeap() noexcept;

// Hands memory the heap holds free back to the operating system (glibc keeps
// freed small blocks in its arenas). It walks the whole heap, so call it after
// releasing a lot at once, not per page. No-op off glibc.
void releaseFreeHeapMemory() noexcept;

inline constexpr unsigned long ProcessHeapMmapThresholdBytes = 1024UL * 1024UL;

} // namespace ketupaview::app
