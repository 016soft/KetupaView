#include "image/image_loading_controller.h"
#include "image/collection_listing_cache.h"
#include "image/collection_position_store.h"
#include "image/collection_position_writer.h"
#include "image/image_decoder.h"
#include "image/image_source_catalog.h"
#include "navigation/archive_open_target.h"
#include "navigation/image_navigation_controller.h"
#include "video/video_formats.h"

#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/collection_path.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonObject>
#include <QJsonDocument>
#include <QMutex>
#include <QMutexLocker>
#include <QSemaphore>
#include <QThread>
#include <QTemporaryDir>

#include <atomic>
#include <algorithm>
#include <functional>
#include <iostream>
#include <vector>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool writeFile(const QString &path, const QByteArray &bytes = QByteArray("synthetic"))
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool createImageFolder(const QString &parent, const QString &name, QString *imagePath = nullptr)
{
    const QString folder = QDir(parent).filePath(name);
    if (!QDir().mkpath(folder)) {
        return false;
    }
    const QString page = QDir(folder).filePath(QStringLiteral("page.png"));
    if (!QImage(8, 6, QImage::Format_ARGB32).save(page)) {
        return false;
    }
    if (imagePath != nullptr) {
        *imagePath = page;
    }
    return true;
}

ketupaview::ui::CollectionDirectoryListing enumerate(const QString &path)
{
    const QFileInfo parent(path);
    if (!parent.exists() || !parent.isDir()) {
        return {ketupaview::ui::CollectionDirectoryListing::Status::InvalidParent, {},
                QStringLiteral("Synthetic parent is missing")};
    }
    if (!parent.isReadable()) {
        return {ketupaview::ui::CollectionDirectoryListing::Status::CannotEnumerate, {},
                QStringLiteral("Synthetic parent is unreadable")};
    }
    return {ketupaview::ui::CollectionDirectoryListing::Status::Ready,
            QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Readable,
                                     QDir::NoSort),
            {}};
}

bool waitUntil(const std::function<bool()> &predicate, int timeoutMilliseconds = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMilliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return predicate();
}

struct ValidationLog final {
    std::vector<QString> archivePaths;
    std::vector<QString> folderPaths;
    std::atomic<int> discoveryEnumerations{0};
    bool archiveListingRanOffGuiThread = false;
    bool folderListingRanOffGuiThread = false;
    QString gatedArchive;
    QSemaphore *archiveStarted = nullptr;
    QSemaphore *releaseArchive = nullptr;

    ketupaview::ui::ImageLoadingFileOperations operations()
    {
        ketupaview::ui::ImageLoadingFileOperations result;
        result.collectionDiscovery.enumerateDirectory = [this](const QString &path) {
            discoveryEnumerations.fetch_add(1, std::memory_order_relaxed);
            return enumerate(path);
        };
        result.listFolder = [this](const QString &path, const QStringList &) {
            folderListingRanOffGuiThread = QCoreApplication::instance() != nullptr &&
                QThread::currentThread() != QCoreApplication::instance()->thread();
            folderPaths.push_back(QFileInfo(path).fileName());
            if (QFileInfo(path).fileName() != QStringLiteral("volume2") &&
                QFileInfo(path).fileName() != QStringLiteral("current")) {
                return std::vector<ketupaview::ImageReference>{};
            }
            return std::vector<ketupaview::ImageReference>{
                {ketupaview::ui::toUtf8Path(QDir(path).filePath(QStringLiteral("page.png"))), {},
                 0, -1}};
        };
        result.listArchive = [this](const QString &path, const QStringList &) {
            archiveListingRanOffGuiThread = QCoreApplication::instance() != nullptr &&
                QThread::currentThread() != QCoreApplication::instance()->thread();
            archivePaths.push_back(QFileInfo(path).fileName());
            if (!gatedArchive.isEmpty() && QFileInfo(path).fileName() == gatedArchive) {
                archiveStarted->release();
                releaseArchive->acquire();
            }
            ketupaview::archive::ListingResult listing;
            listing.backendAvailable = true;
            const QString name = QFileInfo(path).fileName();
            if (name == QStringLiteral("volume3.zip")) {
                listing.error = QStringLiteral("Synthetic corrupt archive");
            } else if (name == QStringLiteral("volume4.cbz") ||
                       name == QStringLiteral("empty.zip")) {
                // Empty archive: no image entries and no error.
            } else if (name == QStringLiteral("target.zip") ||
                       name == QStringLiteral("volume10.7z")) {
                listing.images.push_back({QStringLiteral("page.png"), 1, 1});
            }
            return listing;
        };
        return result;
    }
};

bool metadataOnlyDiscovery()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return false;
    }
    const QString root = temporary.path();
    const QString currentArchive = QDir(root).filePath(QStringLiteral("volume2.zip"));
    if (!writeFile(currentArchive)) {
        return false;
    }
    for (int index = 0; index < 99; ++index) {
        const QString name = QStringLiteral("unselected-%1.%2")
                                 .arg(index, 3, 10, QLatin1Char('0'))
                                 .arg(index % 3 == 0 ? QStringLiteral("ZIP")
                                                     : (index % 3 == 1 ? QStringLiteral("cbz")
                                                                       : QStringLiteral("7z")));
        if (!writeFile(QDir(root).filePath(name), QByteArray("not an archive"))) {
            return false;
        }
    }
    if (!QDir().mkpath(QDir(root).filePath(QStringLiteral("empty sibling folder"))) ||
        !QDir().mkpath(QDir(root).filePath(QStringLiteral("日本語 folder"))) ||
        !writeFile(QDir(root).filePath(QStringLiteral("ignored.rar")))) {
        return false;
    }

    int archiveContentReads = 0;
    int folderContentScans = 0;
    ketupaview::ui::CollectionDiscoveryOperations operations;
    operations.enumerateDirectory = [currentArchive](const QString &path) {
        auto listing = enumerate(path);
        listing.entries.erase(
            std::remove_if(listing.entries.begin(), listing.entries.end(),
                           [&currentArchive](const QFileInfo &entry) {
                               return entry.absoluteFilePath() == currentArchive;
                           }),
            listing.entries.end());
        return listing;
    };
    operations.readArchivePages = [&archiveContentReads](const QString &) {
        ++archiveContentReads;
        return std::vector<ketupaview::ImageReference>{};
    };
    operations.readFolderImages = [&folderContentScans](const QString &) {
        ++folderContentScans;
        return std::vector<ketupaview::ImageReference>{};
    };
    const ketupaview::ImageReference source{ketupaview::ui::toUtf8Path(currentArchive),
                                           "page.png", 1, 1};
    const auto result = ketupaview::ui::collectionsForSource(source, operations);
    bool ok = true;
    ok &= check(result.status == ketupaview::ui::CollectionDiscoveryResult::Status::Ready,
                "metadata-only catalog reports successful parent enumeration");
    ok &= check(result.candidates.size() == 103,
                "catalog includes 101 archive names and two image-candidate folders");
    const auto activeAnchor = std::find_if(
        result.candidates.cbegin(), result.candidates.cend(), [&currentArchive](const auto &item) {
            return ketupaview::ui::fromUtf8Path(item.location) == currentArchive;
        });
    ok &= check(activeAnchor != result.candidates.cend(),
                "active collection remains anchored when parent metadata omits it");
    ok &= check(archiveContentReads == 0,
                "catalog performs zero archive-content reads for unselected siblings");
    ok &= check(folderContentScans == 0,
                "catalog performs zero image-content scans in sibling folders");
    const auto corruptCandidate = std::find_if(
        result.candidates.cbegin(), result.candidates.cend(), [](const auto &candidate) {
            return candidate.displayName == "unselected-001.cbz";
        });
    ok &= check(corruptCandidate != result.candidates.cend(),
                "unselected malformed archive remains a metadata candidate");
    const auto rarCandidate = std::find_if(
        result.candidates.cbegin(), result.candidates.cend(), [](const auto &candidate) {
            return candidate.displayName == "ignored.rar" &&
                   candidate.kind == ketupaview::CollectionKind::Archive;
        });
    ok &= check(rarCandidate != result.candidates.cend(),
                "RAR archives participate in metadata-only sibling discovery");

    ketupaview::ui::CollectionDiscoveryOperations denied;
    denied.enumerateDirectory = [](const QString &) {
        return ketupaview::ui::CollectionDirectoryListing{
            ketupaview::ui::CollectionDirectoryListing::Status::CannotEnumerate, {},
            QStringLiteral("Synthetic document-parent access denied")};
    };
    const auto deniedResult = ketupaview::ui::collectionsForSource(source, denied);
    ok &= check(deniedResult.status ==
                    ketupaview::ui::CollectionDiscoveryResult::Status::CannotEnumerate &&
                    deniedResult.diagnostic.contains(QStringLiteral("Synthetic")),
                "an injected unavailable parent is distinct from an empty catalog");
    return ok;
}

bool queuedNavigationAndTraversal()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return false;
    }
    const QString root = temporary.path();
    QString currentPage;
    if (!createImageFolder(root, QStringLiteral("volume2"), &currentPage) ||
        !writeFile(QDir(root).filePath(QStringLiteral("volume3.zip")), "corrupt") ||
        !writeFile(QDir(root).filePath(QStringLiteral("volume4.cbz")), "empty") ||
        !writeFile(QDir(root).filePath(QStringLiteral("volume10.7z")), "valid")) {
        return false;
    }

    QSemaphore discoveryStarted;
    QSemaphore releaseDiscovery;
    auto firstEnumeration = std::make_shared<std::atomic<bool>>(true);
    ValidationLog log;
    auto operations = log.operations();
    operations.collectionDiscovery.enumerateDirectory =
        [firstEnumeration, &discoveryStarted, &releaseDiscovery, &log](const QString &path) {
            log.discoveryEnumerations.fetch_add(1, std::memory_order_relaxed);
            if (firstEnumeration->exchange(false)) {
                discoveryStarted.release();
                releaseDiscovery.acquire();
            }
            return enumerate(path);
        };
    int discoveryArchiveReads = 0;
    int discoveryFolderScans = 0;
    operations.collectionDiscovery.readArchivePages = [&discoveryArchiveReads](const QString &) {
        ++discoveryArchiveReads;
        return std::vector<ketupaview::ImageReference>{};
    };
    operations.collectionDiscovery.readFolderImages = [&discoveryFolderScans](const QString &) {
        ++discoveryFolderScans;
        return std::vector<ketupaview::ImageReference>{};
    };

    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    std::vector<ketupaview::ImageReference> requested;
    std::vector<QString> statuses;
    ketupaview::ui::ImageNavigationController *navigationPointer = nullptr;
    ketupaview::ui::ImageNavigationController navigation(
        &loader,
        [&requested, &navigationPointer](const ketupaview::ImageReference &source, bool reset,
                                         ketupaview::ui::NavigationOperationId) {
            requested.push_back(source);
            if (reset && navigationPointer != nullptr) {
                navigationPointer->setCurrentSource(source);
            }
        },
        [&statuses](const QString &message, int) { statuses.push_back(message); });
    navigationPointer = &navigation;
    const ketupaview::ImageReference source{ketupaview::ui::toUtf8Path(currentPage), {}, 1, 1};
    navigation.setCurrentSource(source);
    bool ok = discoveryStarted.tryAcquire(1, 5000);
    if (!ok) {
        return check(false, "catalog worker reached deterministic discovery gate");
    }
    navigation.navigateCollection(true, false);
    navigation.navigateCollection(true, false);
    ok &= check(!statuses.empty() && statuses.back().contains(QStringLiteral("Finding")),
                "Next pressed during discovery queues without a false boundary message");
    releaseDiscovery.release();
    ok &= check(loader.waitForPendingLoads(5000) &&
                    waitUntil([&] { return !navigation.collectionDiscoveryLoading(); }),
                "queued navigation completes after the catalog becomes ready");
    ok &= check(requested.size() == 1 &&
                    ketupaview::ui::fromUtf8Path(requested.front().containerPath)
                            .endsWith(QStringLiteral("volume10.7z")),
                "coalesced Next skips corrupt and empty archives to the next valid collection");
    ok &= check(log.archivePaths == std::vector<QString>{QStringLiteral("volume3.zip"),
                                                         QStringLiteral("volume4.cbz"),
                                                         QStringLiteral("volume10.7z")},
                "navigation validates only candidates it reaches in order");
    ok &= check(discoveryArchiveReads == 0 && discoveryFolderScans == 0,
                "queued catalog generation reads zero candidate archive/folder contents");

    navigation.navigateCollection(false, false);
    ok &= check(loader.waitForPendingLoads(5000) &&
                    waitUntil([&] { return !navigation.collectionDiscoveryLoading(); }),
                "reverse traversal returns asynchronously after skipping invalid candidates");
    ok &= check(requested.size() == 2 &&
                    QFileInfo(ketupaview::ui::fromUtf8Path(requested.back().containerPath))
                            .fileName() == QStringLiteral("page.png"),
                "Previous returns from the archive to the valid sibling folder");
    ok &= check(log.archiveListingRanOffGuiThread && log.folderListingRanOffGuiThread,
                "selected archive and folder validation run on worker threads");

    const QString anchored = navigation.currentCollectionLocation();
    navigation.navigateCollection(false, false);
    ok &= check(navigation.currentCollectionLocation() == anchored && requested.size() == 2 &&
                    !statuses.empty() && statuses.back().contains(QStringLiteral("First")),
                "Stop boundary preserves the committed cursor and reports the true first item");
    navigation.setCollectionBoundary(ketupaview::NavigationBoundary::Wrap);
    navigation.navigateCollection(false, false);
    ok &= check(loader.waitForPendingLoads(5000) &&
                    waitUntil([&] { return !navigation.collectionDiscoveryLoading(); }) &&
                    requested.size() == 3 &&
                    ketupaview::ui::fromUtf8Path(requested.back().containerPath)
                            .endsWith(QStringLiteral("volume10.7z")),
                "Wrap traverses from the first collection to the last readable collection");
    const auto volume10Lists = [&log] {
        return std::count(log.archivePaths.cbegin(), log.archivePaths.cend(),
                          QStringLiteral("volume10.7z"));
    };
    ok &= check(volume10Lists() == 1,
                "revisiting an unchanged archive reuses its validated page listing");
    ok &= check(log.discoveryEnumerations.load(std::memory_order_relaxed) == 1,
                "same-parent A-to-B-to-A navigation reuses one sibling catalog");

    if (!writeFile(QDir(root).filePath(QStringLiteral("volume10.7z")),
                   QByteArray("changed synthetic archive revision"))) {
        return false;
    }
    navigation.navigateCollection(true, false);
    ok &= check(loader.waitForPendingLoads(5000) && requested.size() == 4,
                "navigation remains usable after returning from the last collection");
    navigation.navigateCollection(false, false);
    ok &= check(loader.waitForPendingLoads(5000) && requested.size() == 5 &&
                    volume10Lists() == 2,
                "a changed archive revision triggers exactly one listing refresh");
    const auto volume2Lists = [&log] {
        return std::count(log.folderPaths.cbegin(), log.folderPaths.cend(),
                          QStringLiteral("volume2"));
    };
    const int folderListingsBeforeChange = volume2Lists();
    if (!QImage(5, 7, QImage::Format_ARGB32).save(
            QDir(root).filePath(QStringLiteral("volume2/new-page.png")))) {
        return false;
    }
    navigation.navigateCollection(true, false);
    ok &= check(loader.waitForPendingLoads(5000) && requested.size() == 6 &&
                    volume2Lists() == folderListingsBeforeChange + 1,
                "a changed folder revision triggers one fresh page listing");
    ok &= check(log.discoveryEnumerations.load(std::memory_order_relaxed) == 1,
                "archive refresh does not force a sibling-catalog rescan");
    return ok;
}

bool rarAndCbrNeighborTraversal()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return false;
    }
    const QString root = temporary.path();
    const QString currentFolder = QDir(root).filePath(QStringLiteral("volume1"));
    const QString currentImage = QDir(currentFolder).filePath(QStringLiteral("page.png"));
    if (!QDir().mkpath(currentFolder) ||
        !QImage(8, 6, QImage::Format_ARGB32).save(currentImage) ||
        !writeFile(QDir(root).filePath(QStringLiteral("volume2.rar"))) ||
        !writeFile(QDir(root).filePath(QStringLiteral("volume3.cbr")))) {
        return false;
    }

    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.listFolder = ketupaview::ui::folderImages;
    operations.listArchive = [](const QString &path, const QStringList &) {
        ketupaview::archive::ListingResult listing;
        listing.backendAvailable = true;
        const QFileInfo info(path);
        listing.archiveSizeBytes = info.size();
        listing.archiveModifiedTimeMs = info.lastModified().toMSecsSinceEpoch();
        listing.images.push_back({QStringLiteral("nested/page2.png"), 1, 1});
        listing.images.push_back({QStringLiteral("nested/page10.png"), 1, 1});
        return listing;
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    std::vector<ketupaview::ImageReference> requested;
    ketupaview::ui::ImageNavigationController *navigationPointer = nullptr;
    ketupaview::ui::ImageNavigationController navigation(
        &loader,
        [&requested, &navigationPointer](const ketupaview::ImageReference &source, bool reset,
                                         ketupaview::ui::NavigationOperationId) {
            requested.push_back(source);
            if (reset && navigationPointer != nullptr) {
                navigationPointer->setCurrentSource(source);
            }
        },
        [](const QString &, int) {});
    navigationPointer = &navigation;
    navigation.setCurrentSource({ketupaview::ui::toUtf8Path(currentImage), {}, 1, 1});

    const auto finishNavigation = [&] {
        return loader.waitForPendingLoads(5000) &&
               waitUntil([&] {
                   return !navigation.collectionDiscoveryLoading() &&
                          !navigation.navigationBusy();
               });
    };
    bool ok = true;
    navigation.navigateCollection(true, false);
    ok &= check(finishNavigation() && requested.size() == 1 &&
                    QFileInfo(ketupaview::ui::fromUtf8Path(requested.back().containerPath))
                            .fileName() == QStringLiteral("volume2.rar"),
                "collection navigation opens a neighboring RAR archive");
    navigation.navigateCollection(true, false);
    ok &= check(finishNavigation() && requested.size() == 2 &&
                    QFileInfo(ketupaview::ui::fromUtf8Path(requested.back().containerPath))
                            .fileName() == QStringLiteral("volume3.cbr"),
                "collection navigation continues from RAR to neighboring CBR");
    navigation.navigateCollection(false, false);
    ok &= check(finishNavigation() && requested.size() == 3 &&
                    QFileInfo(ketupaview::ui::fromUtf8Path(requested.back().containerPath))
                            .fileName() == QStringLiteral("volume2.rar"),
                "reverse collection navigation returns from CBR to RAR");
    return ok;
}

bool listingCacheBudgetAndDecodedIdentity()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return false;
    }
    ketupaview::ui::CollectionListingCache listingCache;
    bool ok = true;
    for (int index = 0; index < ketupaview::ui::CollectionListingCache::MaxEntries + 12;
         ++index) {
        const QString location = QDir(temporary.path()).filePath(
            QStringLiteral("collection-%1").arg(index));
        const ketupaview::ui::CollectionRevision revision{-1, index + 1, true};
        (void)listingCache.store(
            location, ketupaview::CollectionKind::Directory, revision, 1,
            {{ketupaview::ui::toUtf8Path(QDir(location).filePath(QStringLiteral("page.png"))),
              {}, 128, 1}});
    }
    ok &= check(listingCache.entryCount() <= ketupaview::ui::CollectionListingCache::MaxEntries &&
                    listingCache.estimatedBytes() <=
                        ketupaview::ui::CollectionListingCache::MaxCostKiB * 1024LL,
                "validated listings stay within the 128-entry and 32 MiB budgets");
    const QString newest = QDir(temporary.path()).filePath(
        QStringLiteral("collection-%1")
            .arg(ketupaview::ui::CollectionListingCache::MaxEntries + 11));
    const ketupaview::ui::CollectionRevision newestRevision{
        -1, ketupaview::ui::CollectionListingCache::MaxEntries + 12, true};
    ok &= check(listingCache.lookup(newest, ketupaview::CollectionKind::Directory,
                                    newestRevision, 1).status ==
                    ketupaview::ui::CollectionListingCache::LookupStatus::Hit,
                "the most recently inserted listing remains available");
    ok &= check(listingCache.lookup(newest, ketupaview::CollectionKind::Directory,
                                    {-1, newestRevision.modifiedTimeMs + 1, true}, 1).status ==
                    ketupaview::ui::CollectionListingCache::LookupStatus::Stale,
                "revision mismatch invalidates a cached listing immediately");

    ketupaview::ui::CollectionListingCache disabledListingCache;
    disabledListingCache.setMaximumCostKiB(0);
    (void)disabledListingCache.store(
        QStringLiteral("/cache-disabled"), ketupaview::CollectionKind::Directory,
        {-1, 1, true}, 1, {{"/cache-disabled/image.png", {}, 10, 1}});
    ok &= check(disabledListingCache.entryCount() == 0 &&
                    disabledListingCache.estimatedBytes() == 0,
                "zero listing-cache budget prevents listings from being retained");

    const QString revisionFolder = QDir(temporary.path()).filePath(QStringLiteral("revision-folder"));
    const QString revisionImage = QDir(revisionFolder).filePath(QStringLiteral("page.png"));
    if (!QDir().mkpath(revisionFolder) || !writeFile(revisionImage, QByteArray(10, 'a'))) {
        return false;
    }
    const auto folderRevisionBefore = ketupaview::ui::collectionRevision(
        revisionFolder, ketupaview::CollectionKind::Directory, ketupaview::ui::imageFileExtensions());
    (void)listingCache.store(
        revisionFolder, ketupaview::CollectionKind::Directory, folderRevisionBefore, 1,
        {{ketupaview::ui::toUtf8Path(revisionImage), {}, 10, 1}});
    if (!writeFile(revisionImage, QByteArray(100, 'b'))) {
        return false;
    }
    const auto folderRevisionAfter = ketupaview::ui::collectionRevision(
        revisionFolder, ketupaview::CollectionKind::Directory, ketupaview::ui::imageFileExtensions());
    ok &= check(folderRevisionBefore.valid && folderRevisionAfter.valid &&
                    folderRevisionBefore != folderRevisionAfter &&
                    listingCache.lookup(revisionFolder, ketupaview::CollectionKind::Directory,
                                        folderRevisionAfter, 1).status ==
                        ketupaview::ui::CollectionListingCache::LookupStatus::Stale,
                "metadata fingerprint invalidates folder listings after an in-place image rewrite");

    const QString imagePath = QDir(temporary.path()).filePath(QStringLiteral("cache.png"));
    if (!QImage(8, 8, QImage::Format_ARGB32).save(imagePath)) {
        return false;
    }
    ketupaview::ui::ImageLoadingController loader;
    const ketupaview::ImageReference fileSource{ketupaview::ui::toUtf8Path(imagePath), {}, 1, 1};
    const QImage cachedImage(8, 8, QImage::Format_ARGB32);
    loader.cacheImage(fileSource, cachedImage, false);
    ok &= check(loader.cachedImage(fileSource, false) != nullptr &&
                    loader.cachedImage(fileSource, true) == nullptr,
                "decoded cache separates auto-orientation settings");
    loader.setMaxArchiveImageEntryBytes(1);
    ok &= check(loader.cachedImage(fileSource, false) == nullptr,
                "decoded cache separates archive-entry limit options");
    loader.setMaxArchiveImageEntryBytes(ketupaview::archive::MaxImageEntryBytes);

    // A cached page whose file was rewritten is replaced by the new pixels:
    // shown from the cache first, then loaded again after the background
    // revision check (see also image_loading_generation_tests).
    QImage original(8, 8, QImage::Format_ARGB32);
    original.fill(Qt::red);
    QImage rewritten(8, 8, QImage::Format_ARGB32);
    rewritten.fill(Qt::green);
    if (!original.save(imagePath)) {
        return false;
    }
    std::vector<QRgb> shownColors;
    ketupaview::ui::ImageLoadingController revisionLoader;
    const auto requestCachedPage = [&] {
        revisionLoader.requestImage(fileSource, false, false,
                            [&shownColors](const ketupaview::ImageReference &,
                                           ketupaview::ui::ImageDecodeResult result, bool,
                                           bool current) {
                                if (current && !result.image.isNull()) {
                                    shownColors.push_back(result.image.pixel(0, 0));
                                }
                            });
        return revisionLoader.waitForPendingLoads(5000);
    };
    bool settled = requestCachedPage();
    // A later modification time, so the rewrite is a new revision even on
    // file systems with coarse timestamps.
    QFile replacement(imagePath);
    settled &= rewritten.save(imagePath) && replacement.open(QIODevice::ReadWrite) &&
               replacement.setFileTime(QDateTime::currentDateTime().addSecs(10),
                                       QFileDevice::FileModificationTime);
    replacement.close();
    settled &= requestCachedPage();
    ok &= check(settled && shownColors.size() == 3 && shownColors.at(1) == original.pixel(0, 0) &&
                    shownColors.at(2) == rewritten.pixel(0, 0),
                "a cached image is replaced after its local file revision changes");
    return ok;
}

bool stableFailureAndStaleTarget()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return false;
    }
    const QString root = temporary.path();
    QString currentPage;
    if (!createImageFolder(root, QStringLiteral("current"), &currentPage) ||
        !QDir().mkpath(QDir(root).filePath(QStringLiteral("z-empty")))) {
        return false;
    }

    ValidationLog log;
    auto operations = log.operations();
    operations.listFolder = [&log](const QString &path, const QStringList &) {
        log.folderListingRanOffGuiThread = QCoreApplication::instance() != nullptr &&
            QThread::currentThread() != QCoreApplication::instance()->thread();
        log.folderPaths.push_back(QFileInfo(path).fileName());
        return std::vector<ketupaview::ImageReference>{};
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    std::vector<ketupaview::ImageReference> requests;
    std::vector<QString> statuses;
    ketupaview::ui::ImageNavigationController *navigationPointer = nullptr;
    ketupaview::ui::ImageNavigationController navigation(
        &loader,
        [&requests, &navigationPointer](const ketupaview::ImageReference &source, bool reset,
                                        ketupaview::ui::NavigationOperationId) {
            requests.push_back(source);
            if (reset && navigationPointer != nullptr) {
                navigationPointer->setCurrentSource(source);
            }
        },
        [&statuses](const QString &message, int) { statuses.push_back(message); });
    navigationPointer = &navigation;
    const ketupaview::ImageReference source{ketupaview::ui::toUtf8Path(currentPage), {}, 1, 1};
    navigation.setCurrentSource(source);
    bool ok = loader.waitForPendingLoads(5000) &&
              waitUntil([&] { return !navigation.collectionDiscoveryLoading(); });
    const QString originalLocation = navigation.currentCollectionLocation();
    const ketupaview::ImageReference originalPage = navigation.sequence().currentPage();
    navigation.navigateCollection(true, false);
    ok &= check(loader.waitForPendingLoads(5000) && requests.empty() &&
                    navigation.currentCollectionLocation() == originalLocation &&
                    navigation.sequence().currentPage() == originalPage,
                "all-invalid candidates leave the displayed source and committed cursor unchanged");
    ok &= check(!statuses.empty() && statuses.back().contains(QStringLiteral("readable")),
                "invalid alternatives report no readable collection, not a false boundary");
    ok &= check(log.folderListingRanOffGuiThread,
                "invalid folder candidate validation does not block the GUI thread");

    // A second local root provides a deterministic source switch while an archive
    // candidate listing is suspended in the injected filesystem adapter.
    const QString raceRoot = QDir(root).filePath(QStringLiteral("race"));
    QString secondPage;
    QString raceCurrentPage;
    if (!createImageFolder(raceRoot, QStringLiteral("current"), &raceCurrentPage) ||
        !createImageFolder(raceRoot, QStringLiteral("z-second"), &secondPage) ||
        !writeFile(QDir(raceRoot).filePath(QStringLiteral("target.zip")), "synthetic")) {
        return false;
    }
    QSemaphore archiveStarted;
    QSemaphore releaseArchive;
    ValidationLog raceLog;
    raceLog.gatedArchive = QStringLiteral("target.zip");
    raceLog.archiveStarted = &archiveStarted;
    raceLog.releaseArchive = &releaseArchive;
    ketupaview::ui::ImageLoadingController raceLoader(nullptr, raceLog.operations());
    std::vector<ketupaview::ImageReference> staleRequests;
    ketupaview::ui::ImageNavigationController *racePointer = nullptr;
    ketupaview::ui::ImageNavigationController raceNavigation(
        &raceLoader,
        [&staleRequests, &racePointer](const ketupaview::ImageReference &image, bool reset,
                                      ketupaview::ui::NavigationOperationId) {
            staleRequests.push_back(image);
            if (reset && racePointer != nullptr) {
                racePointer->setCurrentSource(image);
            }
        },
        [](const QString &, int) {});
    racePointer = &raceNavigation;
    raceNavigation.setCurrentSource(
        {ketupaview::ui::toUtf8Path(raceCurrentPage), {}, 1, 1});
    ok &= raceLoader.waitForPendingLoads(5000) &&
          waitUntil([&] { return !raceNavigation.collectionDiscoveryLoading(); });
    raceNavigation.navigateCollection(true, false);
    bool archiveGateReached = false;
    const bool archiveGateObserved = waitUntil([&] {
        archiveGateReached = archiveGateReached || archiveStarted.tryAcquire(1);
        return archiveGateReached;
    });
    ok &= check(archiveGateObserved,
                "selected target validation reached the injected archive gate");
    raceNavigation.sourceSelectionStarted();
    raceNavigation.setCurrentSource(
        {ketupaview::ui::toUtf8Path(secondPage), {}, 1, 1});
    ok &= waitUntil([&] {
        return !raceNavigation.collectionDiscoveryLoading() &&
               raceNavigation.currentCollectionLocation().endsWith(QStringLiteral("z-second"));
    });
    releaseArchive.release();
    ok &= raceLoader.waitForPendingLoads(5000);
    ok &= check(staleRequests.empty() &&
                    raceNavigation.currentCollectionLocation().endsWith(QStringLiteral("z-second")),
                "delayed target validation cannot replace a newer selected source");
    return ok;
}

bool staleCatalogAndDestruction()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return false;
    }
    const QString rootA = QDir(temporary.path()).filePath(QStringLiteral("source-a"));
    const QString rootB = QDir(temporary.path()).filePath(QStringLiteral("source-b"));
    QString pageA;
    QString pageB;
    if (!createImageFolder(rootA, QStringLiteral("current-a"), &pageA) ||
        !createImageFolder(rootB, QStringLiteral("current-b"), &pageB)) {
        return false;
    }

    QSemaphore discoveryStarted;
    QSemaphore releaseDiscovery;
    auto firstEnumeration = std::make_shared<std::atomic<bool>>(true);
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.collectionDiscovery.enumerateDirectory =
        [firstEnumeration, &discoveryStarted, &releaseDiscovery, rootA](const QString &path) {
            if (QDir::cleanPath(path) == QDir::cleanPath(rootA) &&
                firstEnumeration->exchange(false)) {
                discoveryStarted.release();
                releaseDiscovery.acquire();
            }
            return enumerate(path);
        };
    operations.listFolder = ketupaview::ui::folderImages;
    operations.listArchive = ketupaview::archive::listImages;
    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    ketupaview::ui::ImageNavigationController navigation(
        &loader, [](const ketupaview::ImageReference &, bool,
                    ketupaview::ui::NavigationOperationId) {},
        [](const QString &, int) {});
    navigation.setCurrentSource({ketupaview::ui::toUtf8Path(pageA), {}, 1, 1});
    bool ok = check(discoveryStarted.tryAcquire(1, 5000),
                    "first catalog request reached the injected slow-enumeration gate");
    navigation.sourceSelectionStarted();
    navigation.setCurrentSource({ketupaview::ui::toUtf8Path(pageB), {}, 1, 1});
    ok &= check(waitUntil([&] {
                    return !navigation.collectionDiscoveryLoading() &&
                           navigation.currentCollectionLocation().endsWith(
                               QStringLiteral("current-b"));
                }),
                "new source catalog becomes ready while an older enumeration is pending");
    releaseDiscovery.release();
    ok &= loader.waitForPendingLoads(5000);
    ok &= check(navigation.currentCollectionLocation().endsWith(QStringLiteral("current-b")),
                "stale discovery completion cannot replace the newer catalog anchor");

    QSemaphore destructionStarted;
    QSemaphore releaseDestruction;
    ketupaview::ui::ImageLoadingFileOperations destructionOperations;
    destructionOperations.collectionDiscovery.enumerateDirectory =
        [&destructionStarted, &releaseDestruction](const QString &path) {
            destructionStarted.release();
            releaseDestruction.acquire();
            return enumerate(path);
        };
    ketupaview::ui::ImageLoadingController destructionLoader(nullptr,
                                                            destructionOperations);
    auto navigationToDestroy = std::make_unique<ketupaview::ui::ImageNavigationController>(
        &destructionLoader, [](const ketupaview::ImageReference &, bool,
                               ketupaview::ui::NavigationOperationId) {},
        [](const QString &, int) {});
    navigationToDestroy->setCurrentSource({ketupaview::ui::toUtf8Path(pageB), {}, 1, 1});
    ok &= destructionStarted.tryAcquire(1, 5000);
    navigationToDestroy.reset();
    releaseDestruction.release();
    ok &= check(destructionLoader.waitForPendingLoads(5000),
                "queued catalog callback after controller destruction completes safely");
    return ok;
}

// Archive open-target rules: requested member path, then index, then the
// preferred (remembered or first) page.
bool archiveOpenTargetRules()
{
    const std::vector<ketupaview::ImageReference> pages{
        {"/books/v.cbz", "ch1/01.png"}, {"/books/v.cbz", "ch1/02.png"}};
    const auto preferred = [&pages] { return pages.at(1); };
    using ketupaview::ui::selectArchiveOpenTarget;
    const auto byEntry = selectArchiveOpenTarget(pages, QStringLiteral("ch1/./01.png"),
                                                 std::size_t{1}, preferred);
    const auto missingEntry = selectArchiveOpenTarget(pages, QStringLiteral("ch2/01.png"),
                                                      std::nullopt, preferred);
    const auto byIndex = selectArchiveOpenTarget(pages, {}, std::size_t{0}, preferred);
    const auto badIndex = selectArchiveOpenTarget(pages, {}, std::size_t{2}, preferred);
    const auto remembered = selectArchiveOpenTarget(pages, {}, std::nullopt, preferred);
    bool ok = check(byEntry.error.isEmpty() && byEntry.page == pages.at(0),
                    "a requested archive member wins over index and preference");
    ok &= check(!missingEntry.error.isEmpty() && missingEntry.page.containerPath.empty(),
                "a missing requested member is reported");
    ok &= check(byIndex.error.isEmpty() && byIndex.page == pages.at(0) &&
                    !badIndex.error.isEmpty(),
                "a requested index selects its page and rejects out-of-range values");
    ok &= check(remembered.error.isEmpty() && remembered.page == pages.at(1),
                "without a request the preferred page is opened");
    return ok;
}

bool folderListingMatchesCurrentFileCase()
{
    bool ok = true;
#if defined(Q_OS_WIN)
    // NTFS is case-insensitive: a path typed or dropped as B.PNG names the
    // listed b.png, which must not be appended a second time.
    QTemporaryDir directory;
    const bool created = directory.isValid() &&
        QImage(2, 2, QImage::Format_RGB32).save(directory.filePath(QStringLiteral("a.png"))) &&
        QImage(2, 2, QImage::Format_RGB32).save(directory.filePath(QStringLiteral("b.png")));
    const auto pages = ketupaview::ui::folderImages(directory.filePath(QStringLiteral("B.PNG")),
                                                   ketupaview::ui::imageFileExtensions());
    ok &= check(created && pages.size() == 2,
                "Windows folder listing does not duplicate a differently-cased current file");
#endif
    return ok;
}

// Remembered positions store the full collection path in a small JSON file.
// A position that write() accepts must be readable again, also for long
// non-ASCII paths; one that could never be read back must not be written.
bool collectionPositionsForLongPaths()
{
    QTemporaryDir directory;
    ketupaview::ui::CollectionPositionStore store;
    store.setDirectory(directory.filePath(QStringLiteral("positions")));

    // About 5 KB of UTF-8: 1,500 three-byte characters under the temp root.
    QString longPath = directory.path();
    for (int segment = 0; segment < 10; ++segment) {
        longPath += QLatin1Char('/') + QString(150, QChar(0x6F22));
    }
    const bool written = store.write(longPath, 7, 20);
    const auto restored = store.read(longPath, 20);
    bool ok = check(directory.isValid() && written && restored && *restored == 7,
                    "a remembered position for a long non-ASCII path is restored");

    QString veryLongPath = directory.path();
    for (int segment = 0; segment < 200; ++segment) {
        veryLongPath += QLatin1Char('/') + QString(150, QChar(0x6F22));
    }
    ok &= check(store.write(veryLongPath, 1, 2) && store.read(veryLongPath, 2) == 1u,
                "a position for a very long path is remembered (the path is not stored)");
    return ok;
}

// Position files do not reveal the collection; a different key cannot read
// them; files of the older clear-text format are still read and are then
// rewritten in the current format.
bool positionFilesHideTheCollectionPath()
{
    QTemporaryDir directory;
    const QString positions = directory.filePath(QStringLiteral("positions"));
    const QString book = directory.filePath(QStringLiteral("secret-book.cbz"));
    ketupaview::ui::CollectionPositionStore store;
    store.setDirectory(positions);
    store.setKey(QByteArray(32, '\x5a'));
    const bool written = directory.isValid() && store.write(book, 3, 9);
    const QStringList files = QDir(positions).entryList({QStringLiteral("*.json")}, QDir::Files);
    QFile file(files.isEmpty() ? QString() : QDir(positions).filePath(files.front()));
    const QByteArray content = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    file.close();
    bool ok = check(written && files.size() == 1 && !content.isEmpty() &&
                        !content.contains("secret-book") && !content.contains("collectionPath") &&
                        !files.front().contains(QStringLiteral("secret")) &&
                        store.read(book, 9) == 3u,
                    "a position file names neither the collection nor its path");
    ketupaview::ui::CollectionPositionStore otherKey = store;
    otherKey.setKey(QByteArray(32, '\x01'));
    ok &= check(!otherKey.read(book, 9), "positions written under another key are not read");

    // An older-format file: SHA-256 of the path as name, the path inside.
    const QString legacyBook = directory.filePath(QStringLiteral("legacy-book"));
    const QString normalized = ketupaview::normalizedCollectionPath(
        QDir::cleanPath(QDir::fromNativeSeparators(QFileInfo(legacyBook).absoluteFilePath())));
    const QString legacyName = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha256).toHex());
    QJsonObject legacy;
    legacy.insert(QStringLiteral("collectionPath"),
                  QDir::cleanPath(QFileInfo(legacyBook).absoluteFilePath()));
    legacy.insert(QStringLiteral("lastPageIndex"), 4);
    legacy.insert(QStringLiteral("totalPages"), 7);
    const QString legacyFile = QDir(positions).filePath(legacyName + QStringLiteral(".json"));
    const bool legacyWritten =
        writeFile(legacyFile, QJsonDocument(legacy).toJson(QJsonDocument::Compact));
    ok &= check(legacyWritten && store.read(legacyBook, 7) == 4u,
                "an older-format position is still restored");
    ok &= check(store.migrateLegacy() == 1 && !QFileInfo::exists(legacyFile) &&
                    store.read(legacyBook, 7) == 4u && store.storedCount() == 2,
                "migration rewrites older-format positions without the path");
    bool anyPathLeft = false;
    for (const QString &name : QDir(positions).entryList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile migrated(QDir(positions).filePath(name));
        anyPathLeft |= migrated.open(QIODevice::ReadOnly) &&
                       migrated.readAll().contains("collectionPath");
    }
    ok &= check(!anyPathLeft, "no position file holds a collection path after migration");
    return ok;
}

// Folder listings run on pool workers; on a slow or network folder a
// cancelled listing must stop instead of examining every remaining file.
bool cancelledFolderListing()
{
    QTemporaryDir directory;
    QString imagePath;
    const bool created = directory.isValid() &&
                         createImageFolder(directory.path(), QStringLiteral("pages"), &imagePath);
    const auto uncancelled = ketupaview::ui::folderImages(QFileInfo(imagePath).absolutePath(),
                                                               ketupaview::ui::imageFileExtensions());
    const ketupaview::CancellationFlag cancelled = ketupaview::makeCancellationFlag();
    cancelled->store(true);
    const ketupaview::CancellationScope scope(cancelled);
    const auto pages = ketupaview::ui::folderImages(QFileInfo(imagePath).absolutePath(),
                                                               ketupaview::ui::imageFileExtensions());
    return check(created && uncancelled.size() == 1 && pages.empty(),
                 "a cancelled folder listing stops without results");
}

// The video preference decides whether video files are pages. Turning it off
// must not leave cached folder or archive listings that still contain videos.
// The loader's page formats decide this, not a process-wide switch.
bool videoSwitchRefreshesCachedListings()
{
    if (!ketupaview::ui::videoPlaybackAvailable()) {
        return check(true, "video switch listing test skipped: build without video");
    }
    QTemporaryDir directory;
    const QString folder = directory.filePath(QStringLiteral("mixed"));
    const QString archive = directory.filePath(QStringLiteral("mixed.cbz"));
    const bool created = directory.isValid() && QDir().mkpath(folder) &&
        QImage(2, 2, QImage::Format_RGB32).save(QDir(folder).filePath(QStringLiteral("a.png"))) &&
        writeFile(QDir(folder).filePath(QStringLiteral("b.mp4"))) && writeFile(archive);

    ketupaview::ui::ImageLoadingFileOperations operations;
    // Honours the requested extensions like the real archive backend does.
    operations.listArchive = [](const QString &, const QStringList &extensions) {
        ketupaview::archive::ListingResult listing;
        listing.backendAvailable = true;
        for (const QString &name : {QStringLiteral("a.png"), QStringLiteral("b.mp4")}) {
            if (extensions.contains(QFileInfo(name).suffix())) {
                listing.images.push_back({name, 1, 1});
            }
        }
        return listing;
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    ketupaview::ui::ImageNavigationController navigation(
        &loader, [](const ketupaview::ImageReference &, bool,
                    ketupaview::ui::NavigationOperationId) {},
        [](const QString &, int) {});
    const auto settle = [&] {
        waitUntil([&] {
            return !navigation.pageListingPending() && loader.pendingLoadCount() == 0;
        });
    };
    const auto pageCountFor = [&](const ketupaview::ImageReference &source) {
        navigation.setCurrentSource(source);
        settle();
        return navigation.sequence().count();
    };
    const ketupaview::ImageReference folderPage{
        ketupaview::ui::toUtf8Path(QDir(folder).filePath(QStringLiteral("a.png")))};
    const ketupaview::ImageReference archivePage{ketupaview::ui::toUtf8Path(archive), "a.png"};

    loader.setPageFormats(ketupaview::ui::pageFormatsFor(true));
    bool ok = check(created && pageCountFor(folderPage) == 2 && pageCountFor(archivePage) == 2,
                    "with video pages on, folder and archive list the video page");
    const quint64 withVideo = loader.pageFormats().revision;
    loader.setPageFormats(ketupaview::ui::pageFormatsFor(false));
    ok &= check(loader.pageFormats().revision != withVideo &&
                    loader.pageFormats().videoExtensions.isEmpty(),
                "changed page formats get a new revision");
    navigation.supportedFormatsChanged();
    settle();
    ok &= check(navigation.sequence().count() == 1,
                "turning video off lists the current archive again without the video page");
    ok &= check(pageCountFor(folderPage) == 1,
                "after turning video off, a cached folder listing drops the video page");
    ok &= check(pageCountFor(archivePage) == 1,
                "after turning video off, a cached archive listing drops the video page");
    loader.setPageFormats(ketupaview::ui::pageFormatsFor(true));
    // Without supportedFormatsChanged(): the cache alone must notice.
    ok &= check(pageCountFor(archivePage) == 2 && pageCountFor(folderPage) == 2,
                "a listing cached under other page formats is not reused");
    return ok;
}

// A cached listing is valid only for the page formats it was made with.
bool listingCacheKeysOnPageFormats()
{
    ketupaview::ui::CollectionListingCache cache;
    const ketupaview::ui::CollectionRevision revision{10, 20, true};
    (void)cache.store(QStringLiteral("/books/a.cbz"), ketupaview::CollectionKind::Archive,
                      revision, 3, {{"/books/a.cbz", "1.png"}});
    bool ok = check(cache.lookup(QStringLiteral("/books/a.cbz"),
                                 ketupaview::CollectionKind::Archive, revision, 3).status ==
                        ketupaview::ui::CollectionListingCache::LookupStatus::Hit,
                    "a listing is found under the page formats it was made with");
    ok &= check(cache.lookup(QStringLiteral("/books/a.cbz"), ketupaview::CollectionKind::Archive,
                             revision, 4).status ==
                    ketupaview::ui::CollectionListingCache::LookupStatus::Stale,
                "a listing made under other page formats is stale");
    return ok;
}

// One listing uses one set of suffixes from start to end, even when the
// formats change while it runs.
bool listingUsesFormatsFromItsRequest()
{
    QSemaphore listingStarted;
    QSemaphore releaseListing;
    std::vector<QStringList> revisionExtensions;
    QStringList listedExtensions;
    QMutex mutex;
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.getRevision = [&](const QString &, ketupaview::CollectionKind,
                                 const QStringList &extensions) {
        const QMutexLocker lock(&mutex);
        revisionExtensions.push_back(extensions);
        return ketupaview::ui::CollectionRevision{-1, 1, true};
    };
    operations.listFolder = [&](const QString &, const QStringList &extensions) {
        {
            const QMutexLocker lock(&mutex);
            listedExtensions = extensions;
        }
        listingStarted.release();
        releaseListing.acquire();
        return std::vector<ketupaview::ImageReference>{};
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    ketupaview::ui::PageFormats requested = ketupaview::ui::pageFormatsFor(false);
    requested.extensions = {QStringLiteral("png"), QStringLiteral("mp4")};
    requested.videoExtensions = {QStringLiteral("mp4")};
    loader.setPageFormats(requested);
    bool delivered = false;
    loader.requestFolderListing(QStringLiteral("/folder"),
                                [&delivered](ketupaview::ui::FolderListingResult) {
                                    delivered = true;
                                });
    bool ok = check(listingStarted.tryAcquire(1, 5000), "the gated folder listing started");
    loader.setPageFormats(ketupaview::ui::pageFormatsFor(false));
    releaseListing.release();
    ok &= check(waitUntil([&] { return delivered; }), "the gated folder listing is delivered");
    const QMutexLocker lock(&mutex);
    ok &= check(listedExtensions == requested.extensions && revisionExtensions.size() == 2 &&
                    revisionExtensions.front() == requested.extensions &&
                    revisionExtensions.back() == requested.extensions,
                "a listing and its revision checks use the suffixes of its request");
    return ok;
}

// Opening a path needs to know whether it is a folder, which is file system
// access; it runs on a worker and the answer arrives on the GUI thread.
bool openTargetsAreResolvedOffTheGuiThread()
{
    QTemporaryDir directory;
    const QString folder = directory.filePath(QStringLiteral("pages"));
    const QString archive = directory.filePath(QStringLiteral("book.cbz"));
    const QString image = directory.filePath(QStringLiteral("a.png"));
    const bool created = directory.isValid() && QDir().mkpath(folder) && writeFile(archive) &&
                         writeFile(image);
    std::atomic<bool> inspectedOnGuiThread{false};
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.inspectOpenTarget = [&inspectedOnGuiThread](const QString &path) {
        if (QThread::currentThread() == QCoreApplication::instance()->thread()) {
            inspectedOnGuiThread = true;
        }
        return ketupaview::ui::inspectOpenTarget(path);
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, operations);
    std::vector<ketupaview::ui::OpenTarget> targets;
    bool callbacksOnGuiThread = true;
    for (const QString &path : {folder, archive, image}) {
        loader.requestOpenTarget(path, [&](ketupaview::ui::OpenTarget target) {
            callbacksOnGuiThread &=
                QThread::currentThread() == QCoreApplication::instance()->thread();
            targets.push_back(std::move(target));
        });
    }
    const bool answeredLater = targets.empty();
    bool ok = check(created && answeredLater && loader.waitForPendingLoads(5000) &&
                        targets.size() == 3 && callbacksOnGuiThread && !inspectedOnGuiThread,
                    "open targets are inspected on a worker and answered on the GUI thread");
    using Kind = ketupaview::ui::OpenTarget::Kind;
    std::sort(targets.begin(), targets.end(), [](const auto &left, const auto &right) {
        return left.absolutePath < right.absolutePath;
    });
    ok &= check(targets.size() == 3 && targets.at(0).kind == Kind::File &&
                    targets.at(1).kind == Kind::Archive && targets.at(2).kind == Kind::Directory &&
                    targets.at(2).readable && targets.at(2).absolutePath == folder,
                "open targets classify a file, an archive and a readable folder");
    return ok;
}

// Reading positions are written off the GUI thread: not while the page is
// shown, but shortly after, coalesced per collection, and at once when
// another collection is recorded.
bool positionsAreWrittenInTheBackground()
{
    QTemporaryDir directory;
    const QString positions = directory.filePath(QStringLiteral("positions"));
    const QString folder = directory.filePath(QStringLiteral("book"));
    const bool created = directory.isValid() && QDir().mkpath(folder);
    const ketupaview::ImageReference page{
        ketupaview::ui::toUtf8Path(QDir(folder).filePath(QStringLiteral("02.png")))};
    const auto stateFiles = [&positions] {
        return QDir(positions).entryList({QStringLiteral("*.json")}, QDir::Files);
    };
    bool ok = true;
    {
        ketupaview::ui::ImageLoadingController loader;
        ketupaview::ui::ImageNavigationController navigation(
            &loader, [](const ketupaview::ImageReference &, bool,
                        ketupaview::ui::NavigationOperationId) {},
            [](const QString &, int) {});
        navigation.setPositionStoreDirectory(positions);
        (void)navigation.persistCurrentPosition(page, 1, 3, true);
        ok &= check(created && stateFiles().isEmpty(),
                    "showing a page does not write its position on the GUI thread");
        ok &= check(waitUntil([&] { return stateFiles().size() == 1; }, 10000),
                    "the position is written shortly afterwards");
    }

    std::vector<std::pair<QString, std::size_t>> writes;
    QMutex mutex;
    std::atomic<bool> wroteOnGuiThread{false};
    ketupaview::ui::CollectionPositionWriter writer(
        60'000, [&](const ketupaview::ui::CollectionPositionStore &, const QString &location,
                    std::size_t index, std::size_t) {
            if (QThread::currentThread() == QCoreApplication::instance()->thread()) {
                wroteOnGuiThread = true;
            }
            const QMutexLocker lock(&mutex);
            writes.emplace_back(location, index);
            return true;
        });
    const auto writeCount = [&] {
        const QMutexLocker lock(&mutex);
        return writes.size();
    };
    writer.record(QStringLiteral("/books/a"), 1, 10);
    writer.record(QStringLiteral("/books/a"), 2, 10);
    writer.record(QStringLiteral("/books/b"), 5, 10);
    ok &= check(waitUntil([&] { return writeCount() == 1; }) && writer.pendingCount() == 1,
                "recording another collection writes the previous one at once");
    ok &= check(writer.flushAndWait(5000) && writeCount() == 2 && !wroteOnGuiThread,
                "a flush writes the rest, off the GUI thread");
    const QMutexLocker lock(&mutex);
    ok &= check(writes.size() == 2 && writes.at(0) == std::pair(QStringLiteral("/books/a"),
                                                                 std::size_t{2}) &&
                    writes.at(1) == std::pair(QStringLiteral("/books/b"), std::size_t{5}),
                "only the newest position of each collection is written");
    return ok;
}

// Reading positions are kept without limit by default; with a limit the
// ones written longest ago go first. They can all be forgotten, and only
// files named like the store's own are ever removed.
bool positionStoreLimitAndClear()
{
    QTemporaryDir directory;
    const QString positions = directory.filePath(QStringLiteral("positions"));
    ketupaview::ui::CollectionPositionStore store;
    store.setDirectory(positions);
    const auto listing = [&positions] {
        return QDir(positions).entryList({QStringLiteral("*.json")}, QDir::Files);
    };
    bool written = directory.isValid();
    const QDateTime now = QDateTime::currentDateTime();
    constexpr int Written = 5;
    for (int index = 0; index < Written; ++index) {
        const QStringList before = listing();
        written &= store.write(directory.filePath(QStringLiteral("book-%1").arg(index)), 0, 1);
        for (const QString &name : listing()) {
            if (!before.contains(name)) {
                // book-0 is the oldest, book-4 the newest.
                QFile file(QDir(positions).filePath(name));
                written &= file.open(QIODevice::ReadWrite) &&
                           file.setFileTime(now.addDays(index - Written),
                                            QFileDevice::FileModificationTime);
            }
        }
    }
    const QString foreign = QDir(positions).filePath(QStringLiteral("notes.json"));
    written &= writeFile(foreign);
    bool ok = check(written && store.storedCount() == Written && store.prune() == 0,
                    "without a limit every position is kept");
    store.setMaximumEntries(3);
    ok &= check(store.prune() == 2 && store.storedCount() == 3 &&
                    !store.read(directory.filePath(QStringLiteral("book-1")), 1) &&
                    store.read(directory.filePath(QStringLiteral("book-2")), 1) &&
                    QFileInfo::exists(foreign),
                "with a limit the positions written longest ago are removed");
    const QString recent = directory.filePath(QStringLiteral("recent"));
    const QString aged = directory.filePath(QStringLiteral("aged"));
    ok &= check(store.clear() == 3 && store.storedCount() == 0 && QFileInfo::exists(foreign),
                "clearing removes every position and nothing else");

    ketupaview::ui::CollectionPositionWriter writer(60'000);
    writer.setDirectory(positions);
    writer.record(recent, 0, 1);
    int counted = -1;
    writer.countStored([&counted](int count) { counted = count; });
    ok &= check(waitUntil([&] { return counted >= 0; }) && counted == 1,
                "counting includes the positions still waiting to be written");
    writer.record(aged, 0, 1);
    int removed = -1;
    writer.clearStored([&removed](int count) { removed = count; });
    ok &= check(waitUntil([&] { return removed >= 0; }) && removed == 1 &&
                    writer.pendingCount() == 0 && writer.flushAndWait(5000) &&
                    store.storedCount() == 0,
                "clearing also forgets the positions waiting to be written");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    bool ok = true;
    ok &= metadataOnlyDiscovery();
    ok &= queuedNavigationAndTraversal();
    ok &= rarAndCbrNeighborTraversal();
    ok &= stableFailureAndStaleTarget();
    ok &= staleCatalogAndDestruction();
    ok &= listingCacheBudgetAndDecodedIdentity();
    ok &= folderListingMatchesCurrentFileCase();
    ok &= archiveOpenTargetRules();
    ok &= collectionPositionsForLongPaths();
    ok &= cancelledFolderListing();
    ok &= videoSwitchRefreshesCachedListings();
    ok &= listingCacheKeysOnPageFormats();
    ok &= listingUsesFormatsFromItsRequest();
    ok &= openTargetsAreResolvedOffTheGuiThread();
    ok &= positionsAreWrittenInTheBackground();
    ok &= positionStoreLimitAndClear();
    ok &= positionFilesHideTheCollectionPath();
    return ok ? 0 : 1;
}
