#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/natural_order.h>
#include <ketupaview/core/slideshow_sequence.h>
#include <ketupaview/core/view_transform.h>

#include <cmath>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool near(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

} // namespace

int main()
{
    bool ok = true;

    ok &= check(ketupaview::compareNaturalNames(QStringLiteral("page2"),
                                               QStringLiteral("page10")) < 0,
                "shared natural ordering compares numeric runs by value");

    ketupaview::CollectionNavigator collections;
    collections.setCollections({
        {"/library/volume10", "volume10", ketupaview::CollectionKind::Directory},
        {"/library/volume2.cbz", "volume2.cbz", ketupaview::CollectionKind::Archive},
        {"/library/volume1", "volume1", ketupaview::CollectionKind::Directory},
        {"/library/volume3.zip", "volume3.zip", ketupaview::CollectionKind::Archive},
    }, "/library/volume2.cbz");
    ok &= check(collections.count() == 4 && collections.current() != nullptr &&
                    collections.current()->location == "/library/volume2.cbz" &&
                    collections.currentIndex() == 1,
                "mixed folder/archive collections use natural order and retain current item");
    ok &= check(collections.next() && collections.current()->location == "/library/volume3.zip" &&
                    collections.next() && collections.current()->location == "/library/volume10" &&
                    !collections.next(),
                "collection navigation advances across archives and folders then stops");
    ok &= check(collections.previous() && collections.current()->location == "/library/volume3.zip" &&
                    collections.previous() && collections.current()->location == "/library/volume2.cbz" &&
                    collections.previous() && collections.current()->location == "/library/volume1" &&
                    !collections.previous(),
                "reverse collection navigation stops at the first collection");
    collections.setBoundaryBehavior(ketupaview::CollectionBoundaryBehavior::Wrap);
    ok &= check(collections.previous() && collections.current()->location == "/library/volume10" &&
                    collections.next() && collections.current()->location == "/library/volume1",
                "collection boundary policy can wrap in both directions");
    collections.setCollections({
        {"/library/volume1", "volume1", ketupaview::CollectionKind::Directory},
        {"/library/volume2", "volume2", ketupaview::CollectionKind::Directory},
    }, "/library/missing");
    ok &= check(!collections.hasCurrent() && collections.current() == nullptr &&
                    !collections.next() && !collections.previous(),
                "a missing catalog anchor stays explicit instead of silently selecting index zero");
    collections.setCollections({
        {"/library/only", "only", ketupaview::CollectionKind::Directory},
    }, "/library/only");
    collections.setBoundaryBehavior(ketupaview::CollectionBoundaryBehavior::Wrap);
    ok &= check(collections.hasCurrent() && !collections.next() && !collections.previous(),
                "wrapping a single-item catalog never reopens its active collection");
    collections.setCollections({}, {});
    ok &= check(collections.count() == 0 && !collections.hasCurrent() && !collections.next(),
                "an empty collection catalog has no synthetic current item");

    ketupaview::ViewTransform transform;
    transform.setImageSize({1600.0, 900.0});
    transform.setViewportSize({800.0, 600.0});
    transform.fitToViewport();
    ok &= check(near(transform.scale(), 0.5), "fit uses the smaller viewport scale");
    ok &= check(near(transform.origin().x, 0.0) && near(transform.origin().y, 75.0),
                "fit centers the image in the viewport");

    transform.fitToWidth();
    ok &= check(near(transform.scale(), 0.5), "fit-to-width scales to the viewport width");
    transform.setViewportSize({1000.0, 600.0});
    ok &= check(near(transform.scale(), 0.625), "fit-to-width follows viewport resizing");
    transform.setImageSize({900.0, 1600.0});
    ok &= check(near(transform.scale(), 1000.0 / 900.0),
                "fit-to-width is retained when the image dimensions change");
    transform.fitToViewport();
    transform.setImageSize({900.0, 1600.0});
    ok &= check(near(transform.scale(), 600.0 / 1600.0),
                "fit-to-window is retained when the image dimensions change");

    const ketupaview::Point anchor{240.0, 210.0};
    const ketupaview::Point imagePoint = transform.mapWidgetToImage(anchor);
    transform.zoomAt(anchor, 1.5);
    const ketupaview::Point imagePointAfterZoom = transform.mapWidgetToImage(anchor);
    ok &= check(near(imagePoint.x, imagePointAfterZoom.x) &&
                    near(imagePoint.y, imagePointAfterZoom.y),
                "zoom preserves the image point under the cursor");

    const ketupaview::Point originBeforePan = transform.origin();
    transform.panBy({12.0, -7.0});
    ok &= check(near(transform.origin().x, originBeforePan.x + 12.0) &&
                    near(transform.origin().y, originBeforePan.y - 7.0),
                "pan applies pointer movement to the image origin");

    const double scaleBeforeResize = transform.scale();
    const ketupaview::Point centerBeforeResize{
        transform.origin().x + 900.0 * scaleBeforeResize / 2.0,
        transform.origin().y + 1600.0 * scaleBeforeResize / 2.0};
    transform.setImageSize({1600.0, 900.0});
    const ketupaview::Point centerAfterResize{
        transform.origin().x + 1600.0 * transform.scale() / 2.0,
        transform.origin().y + 900.0 * transform.scale() / 2.0};
    ok &= check(near(transform.scale(), scaleBeforeResize) &&
                    near(centerBeforeResize.x, centerAfterResize.x) &&
                    near(centerBeforeResize.y, centerAfterResize.y),
                "zoom and image center are preserved when image dimensions change");

    transform.showActualSize();
    ok &= check(near(transform.scale(), 1.0), "actual-size mode uses one image pixel per widget unit");

    ketupaview::ImageSequence sequence;
    sequence.setFiles({"a.png", "b.png", "c.png"}, "b.png");
    ok &= check(sequence.hasCurrent() && sequence.currentFile() == "b.png" &&
                    sequence.currentIndex() == 1,
                "sequence selects the opened file");
    ok &= check(sequence.next() && sequence.currentFile() == "c.png", "sequence advances");
    ok &= check(!sequence.next(), "sequence stops at the last image without wrapping");
    ok &= check(sequence.select(0) && sequence.currentFile() == "a.png" &&
                    !sequence.select(3) && sequence.select(2) &&
                    sequence.currentFile() == "c.png",
                "sequence can safely select an explicit page index");
    ok &= check(sequence.previous() && sequence.currentFile() == "b.png", "sequence goes backward");
    ok &= check(sequence.previous() && sequence.currentFile() == "a.png" &&
                    sequence.previous(true) && sequence.currentFile() == "c.png" &&
                    sequence.next(true) && sequence.currentFile() == "a.png",
                "sequence can wrap independently when configured");
    sequence.setFiles({}, "missing.png");
    ok &= check(!sequence.hasCurrent() && sequence.count() == 0, "empty sequence is safe");

    const ketupaview::ImageReference archivePage2{"/library/issue.cbz", "pages/page2.png"};
    const ketupaview::ImageReference archivePage10{"/library/issue.cbz", "pages/page10.png"};
    ok &= check(archivePage2.isArchiveEntry() &&
                    archivePage2.cacheKey() != archivePage10.cacheKey() &&
                    archivePage2.cacheKey() != archivePage2.containerPath,
                "archive page identities remain distinct from files and sibling entries");
    sequence.setPages({archivePage2, archivePage10}, archivePage2);
    ok &= check(sequence.currentPage() == archivePage2 && sequence.next() &&
                    sequence.currentPage() == archivePage10,
                "page sequence navigates archive references independently of collection model");

    ketupaview::SlideshowSequence slideshow;
    auto advance = slideshow.next(3, 1);
    ok &= check(advance.targetIndex == 2 && !advance.finished,
                "sequential slideshow advances to the next page");
    advance = slideshow.next(3, 2);
    ok &= check(!advance.targetIndex && advance.finished,
                "sequential slideshow stops at the last page by default");
    slideshow.setRepeat(true);
    advance = slideshow.next(3, 2);
    ok &= check(advance.targetIndex == 0 && !advance.finished,
                "repeat restarts a sequential slideshow at the first page");
    slideshow.setRandom(true);
    slideshow.setRepeat(false);
    slideshow.reset();
    std::vector<std::size_t> randomPass;
    std::size_t currentIndex = 1;
    for (int i = 0; i < 3; ++i) {
        advance = slideshow.next(4, currentIndex);
        if (advance.targetIndex) {
            randomPass.push_back(*advance.targetIndex);
            currentIndex = *advance.targetIndex;
        }
    }
    advance = slideshow.next(4, currentIndex);
    std::sort(randomPass.begin(), randomPass.end());
    ok &= check(randomPass.size() == 3 &&
                    std::adjacent_find(randomPass.begin(), randomPass.end()) == randomPass.end() &&
                    randomPass[0] != 1 && randomPass[1] != 1 && randomPass[2] != 1 &&
                    advance.finished,
                "random slideshow shuffles every other page once, then stops without repeat");
    slideshow.setRepeat(true);
    slideshow.reset();
    advance = slideshow.next(2, 0);
    const auto firstRandomTarget = advance.targetIndex;
    advance = slideshow.next(2, *firstRandomTarget);
    ok &= check(firstRandomTarget == 1 && advance.targetIndex == 0 && !advance.finished,
                "random repeat starts a fresh shuffled pass after visiting every page");

    return ok ? 0 : 1;
}
