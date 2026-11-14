#pragma once

#include <QtGlobal>

namespace ketupaview::ui {

// The process's memory use as the operating system and the C heap report it.
// Each value is -1 where the platform does not provide it:
//
// - resident: physical memory mapped now (Linux VmRSS, Windows working set);
//   includes shared libraries and other file-backed pages;
// - peak resident: the high-water mark of resident over the whole process
//   lifetime, so it can predate the measurement (Linux VmHWM, Windows peak
//   working set);
// - anonymous resident (Linux RssAnon): resident heap and other memory that
//   is not backed by a file, the part the image caches live in;
// - committed (Windows PagefileUsage): memory committed for this process
//   alone, resident or not;
// - heap in use / heap free (glibc mallinfo2): bytes the allocator has handed
//   out, and bytes it has taken from the system but holds free in its arenas.
//   A large free figure means freed images are retained, not leaked.
struct ProcessMemory final {
    qint64 residentBytes = -1;
    qint64 peakResidentBytes = -1;
    qint64 anonymousResidentBytes = -1;
    qint64 committedBytes = -1;
    qint64 heapInUseBytes = -1;
    qint64 heapFreeBytes = -1;
};

// Cheap enough to call a few times a second (one small /proc read on Linux,
// one system call on Windows, plus a walk of the malloc arenas on glibc).
[[nodiscard]] ProcessMemory readProcessMemory() noexcept;

} // namespace ketupaview::ui
