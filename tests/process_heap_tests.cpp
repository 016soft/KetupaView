// configureProcessHeap(): image-sized buffers get their own mapping, so
// freeing one returns it to the system instead of leaving it in an arena.
#include "app/process_heap.h"

#include <cstdlib>
#include <cstring>
#include <iostream>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

} // namespace

int main()
{
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
    if (std::getenv("MALLOC_MMAP_THRESHOLD_") != nullptr ||
        std::getenv("GLIBC_TUNABLES") != nullptr) {
        std::cout << "SKIP: malloc tunables are set in the environment\n";
        return 0;
    }
    ketupaview::app::configureProcessHeap();
    constexpr std::size_t PageBytes = 4U * 1024U * 1024U;
    bool ok = true;
    // Without the fixed threshold, freeing the first block raises glibc's
    // threshold above 4 MiB and the second one comes from the arena.
    for (int round = 0; round < 2; ++round) {
        const std::size_t mappedBefore = mallinfo2().hblkhd;
        void *page = std::malloc(PageBytes);
        if (page == nullptr) {
            return 2;
        }
        std::memset(page, 1, PageBytes);
        const std::size_t mappedWhileHeld = mallinfo2().hblkhd;
        std::free(page);
        const std::size_t mappedAfter = mallinfo2().hblkhd;
        ok &= check(mappedWhileHeld >= mappedBefore + PageBytes && mappedAfter == mappedBefore,
                    round == 0 ? "an image-sized buffer is mapped and unmapped on free"
                               : "a later image-sized buffer is still mapped and unmapped");
    }
    const std::size_t mappedBefore = mallinfo2().hblkhd;
    void *small = std::malloc(64U * 1024U);
    ok &= check(small != nullptr && mallinfo2().hblkhd == mappedBefore,
                "small allocations stay in the arenas");
    std::free(small);
    return ok ? 0 : 1;
#else
    ketupaview::app::configureProcessHeap();
    std::cout << "SKIP: the heap tuning only applies to glibc\n";
    return 0;
#endif
}
