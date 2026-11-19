// Keeping only the decoded pages near the current one, and releasing the
// image caches while the window is minimized.
#include "image/image_loading_controller.h"
#include "window/minimized_memory_release.h"

#include <ketupaview/core/image_sequence.h>

#include <QApplication>
#include <QWidget>

#include <iostream>
#include <vector>

namespace {

using ketupaview::ImageReference;
using ketupaview::ui::ImageLoadingController;

constexpr int PageCount = 20;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

ImageReference page(int index)
{
    return ImageReference{"book.zip",
                          ketupaview::ui::toUtf8Path(QStringLiteral("p%1").arg(index)), 1, 1};
}

ketupaview::ImageSequence pagesAt(int current)
{
    std::vector<ImageReference> references;
    for (int index = 0; index < PageCount; ++index) {
        references.push_back(page(index));
    }
    ketupaview::ImageSequence sequence;
    sequence.setPages(references, page(current));
    return sequence;
}

// A loader whose cache holds every page, decoded or not; decodes (of pages
// the prefetcher finds missing) never run because all pages are cached.
void cacheAllPages(ImageLoadingController &loader)
{
    QImage image(64, 64, QImage::Format_RGB32);
    image.fill(Qt::gray);
    for (int index = 0; index < PageCount; ++index) {
        loader.cacheImage(page(index), image);
    }
}

QList<int> cachedPages(const ImageLoadingController &loader)
{
    QList<int> cached;
    for (int index = 0; index < PageCount; ++index) {
        if (loader.cachedImage(page(index)) != nullptr) {
            cached.append(index);
        }
    }
    return cached;
}

bool distantPagesAreReleased()
{
    bool ok = true;
    {
        ImageLoadingController loader;
        loader.setCacheMaximumCostKiB(64 * 1024);
        loader.setPrefetchSettings({2, 1, 50, true});
        cacheAllPages(loader);
        loader.prefetchNeighbors(pagesAt(10), false);
        (void)loader.waitForPendingLoads(5000);
        ok &= check(cachedPages(loader) == QList<int>({8, 9, 10, 11, 12}),
                    "only the current page, two ahead and two behind stay decoded");
    }
    {
        ImageLoadingController loader;
        loader.setCacheMaximumCostKiB(64 * 1024);
        loader.setPrefetchSettings({0, 1, 50, true});
        cacheAllPages(loader);
        loader.prefetchNeighbors(pagesAt(10), false);
        ok &= check(cachedPages(loader) == QList<int>({8, 9, 10, 11}),
                    "with prefetching off one page ahead and two behind stay decoded");
    }
    {
        ImageLoadingController loader;
        loader.setCacheMaximumCostKiB(64 * 1024);
        loader.setPrefetchSettings({2, 1, 50, false});
        cacheAllPages(loader);
        loader.prefetchNeighbors(pagesAt(10), false);
        (void)loader.waitForPendingLoads(5000);
        ok &= check(cachedPages(loader).size() == PageCount,
                    "with the option off every page stays until the budget is full");
        loader.releaseDecodedPages(pagesAt(10), false);
        ok &= check(cachedPages(loader) == QList<int>({10}),
                    "releasing keeps only the current page, whatever the option");
    }
    return ok;
}

bool minimizingReleasesOnce()
{
    bool ok = true;
    QWidget window;
    bool enabled = true;
    int releases = 0;
    int restores = 0;
    ketupaview::ui::MinimizedMemoryRelease release(
        window, {[&] { return enabled; }, [&] { ++releases; }, [&] { ++restores; }});
    window.setWindowState(Qt::WindowMinimized);
    ok &= check(releases == 1 && release.released(), "minimizing releases the caches");
    window.setWindowState(Qt::WindowMinimized | Qt::WindowMaximized);
    ok &= check(releases == 1, "a state change while minimized does not release again");
    window.setWindowState(Qt::WindowNoState);
    ok &= check(restores == 1 && !release.released(), "restoring loads the nearby pages again");
    window.setWindowState(Qt::WindowMaximized);
    ok &= check(restores == 1, "a change between visible states is not a restore");
    enabled = false;
    window.setWindowState(Qt::WindowMinimized);
    window.setWindowState(Qt::WindowNoState);
    ok &= check(releases == 1 && restores == 1, "with the option off nothing is released");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = distantPagesAreReleased();
    ok &= minimizingReleasesOnce();
    return ok ? 0 : 1;
}
