#include "process_heap.h"

// Included unconditionally: __GLIBC__ is only defined once a C library
// header has been seen.
#include <cstdlib>
#include <cstring>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace ketupaview::app {

void configureProcessHeap() noexcept
{
#if defined(__GLIBC__)
    // Respect an explicit choice (for comparisons or debugging).
    if (std::getenv("MALLOC_MMAP_THRESHOLD_") != nullptr) {
        return;
    }
    const char *tunables = std::getenv("GLIBC_TUNABLES");
    if (tunables != nullptr && std::strstr(tunables, "glibc.malloc.mmap_threshold") != nullptr) {
        return;
    }
    // Setting it also switches off glibc's dynamic threshold adjustment.
    (void)mallopt(M_MMAP_THRESHOLD, static_cast<int>(ProcessHeapMmapThresholdBytes));
#endif
}

void releaseFreeHeapMemory() noexcept
{
#if defined(__GLIBC__)
    (void)malloc_trim(0);
#endif
}

} // namespace ketupaview::app
