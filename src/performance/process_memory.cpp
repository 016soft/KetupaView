#include "process_memory.h"

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(Q_OS_LINUX)
#include <cstdio>
#include <cstring>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#endif

namespace ketupaview::ui {
namespace {

#if defined(Q_OS_LINUX)
// Reads the "Name:   1234 kB" lines of /proc/self/status. Plain stdio keeps
// this free of Qt file machinery and allocation-light.
void readProcStatus(ProcessMemory &memory) noexcept
{
    std::FILE *status = std::fopen("/proc/self/status", "re");
    if (status == nullptr) {
        return;
    }
    char line[256];
    while (std::fgets(line, sizeof line, status) != nullptr) {
        const auto field = [&line](const char *name, qint64 &target) {
            const std::size_t length = std::strlen(name);
            long long kib = 0;
            if (std::strncmp(line, name, length) == 0 &&
                std::sscanf(line + length, " %lld", &kib) == 1) {
                target = static_cast<qint64>(kib) * 1024;
            }
        };
        field("VmRSS:", memory.residentBytes);
        field("VmHWM:", memory.peakResidentBytes);
        field("RssAnon:", memory.anonymousResidentBytes);
    }
    std::fclose(status);
}
#endif

} // namespace

ProcessMemory readProcessMemory() noexcept
{
    ProcessMemory memory;
#if defined(Q_OS_WIN)
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof counters;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters) != 0) {
        memory.residentBytes = static_cast<qint64>(counters.WorkingSetSize);
        memory.peakResidentBytes = static_cast<qint64>(counters.PeakWorkingSetSize);
        memory.committedBytes = static_cast<qint64>(counters.PagefileUsage);
    }
#elif defined(Q_OS_LINUX)
    readProcStatus(memory);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
    // Large allocations served by mmap (hblkhd) are in use until freed, and
    // freeing returns them to the system at once; arena memory (uordblks in
    // use, fordblks free) stays with the process.
    const struct mallinfo2 heap = mallinfo2();
    memory.heapInUseBytes = static_cast<qint64>(heap.uordblks + heap.hblkhd);
    memory.heapFreeBytes = static_cast<qint64>(heap.fordblks);
#endif
#endif
    return memory;
}

} // namespace ketupaview::ui
