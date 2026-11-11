#include "main_window_smoke_tests.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/archive/archive_format.h>

#include "image/image_decoder.h"
#include "image/image_source_catalog.h"
#include "performance/navigation_performance.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QTemporaryDir>
#include <QTextStream>
#include <QElapsedTimer>


#include <algorithm>
#include <vector>

namespace {

bool check(bool condition, const char *description)
{
    QTextStream stream(condition ? stdout : stderr);
    stream << (condition ? "PASS: " : "FAIL: ") << description << Qt::endl;
    return condition;
}

QString fixturePath(const QString &name)
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(name);
}

bool hasEntry(const ketupaview::archive::ListingResult &listing, const QString &path)
{
    return std::any_of(listing.images.cbegin(), listing.images.cend(),
                       [&path](const auto &entry) { return entry.path == path; });
}

bool decodedPixelMatches(const QString &archivePath, const QString &entryPath,
                         const QColor &expected)
{
    const auto result = ketupaview::archive::readImageEntry(archivePath, entryPath);
    QImage decoded;
    return result.error.isEmpty() && decoded.loadFromData(result.bytes) &&
           decoded.pixelColor(0, 0) == expected;
}

bool recordReadTiming(const QString &archivePath,
                      const ketupaview::archive::ListingResult &listing,
                      const QString &label)
{
    if (listing.images.empty()) {
        return false;
    }
    const std::size_t last = listing.images.size() - 1;
    const std::size_t middle = listing.images.size() / 2;
    for (const std::size_t index : {std::size_t(0), middle, last}) {
        std::vector<qint64> samples;
        for (int iteration = 0; iteration < 7; ++iteration) {
            QElapsedTimer timer;
            timer.start();
            const auto read = ketupaview::archive::readImageEntry(
                archivePath, listing.images[index].path);
            const qint64 elapsed = timer.nsecsElapsed();
            if (!read.error.isEmpty() || read.bytes.isEmpty()) {
                return false;
            }
            samples.push_back(elapsed);
        }
        std::sort(samples.begin(), samples.end());
        QTextStream(stdout) << "RAR_PERF archive=" << label
                            << " page=" << index
                            << " member=" << listing.images[index].path
                            << " read_p50_ns=" << samples[samples.size() / 2] << Qt::endl;
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = true;

    const QString rar3Path = fixturePath(QStringLiteral("rar3_images.rar"));
    const QString rar5Path = fixturePath(QStringLiteral("rar5_images.rar"));
    const QString solidPath = fixturePath(QStringLiteral("rar5_solid_images.rar"));
    const QString cbrPath = fixturePath(QStringLiteral("cbr_navigation.cbr"));
    const QString encryptedPath = fixturePath(QStringLiteral("rar5_encrypted.rar"));
    const QString excessiveHeadersPath = fixturePath(QStringLiteral("rar5_many_headers.rar"));
    const QString mediaPath = fixturePath(QStringLiteral("rar5_media.cbr"));

    const auto rar3 = ketupaview::archive::listImages(rar3Path, {QStringLiteral("png")});
    ok &= check(rar3.error.isEmpty() && rar3.backendAvailable && rar3.images.size() == 2 &&
                    rar3.images[0].path == QStringLiteral("nested/page2.png") &&
                    rar3.images[1].path == QStringLiteral("nested/page10.png"),
                "RAR3 image entries list in natural order through libarchive");
    ok &= check(decodedPixelMatches(rar3Path, QStringLiteral("nested/page2.png"),
                                    QColor(20, 60, 220)) &&
                    decodedPixelMatches(rar3Path, QStringLiteral("nested/page10.png"),
                                        QColor(220, 30, 40)),
                "RAR3 members decode as real PNG images with expected pixels");
    ok &= check(recordReadTiming(rar3Path, rar3, QStringLiteral("rar3-stored")),
                "RAR3 first/middle/last member read samples complete");

    const auto rar5 = ketupaview::archive::listImages(rar5Path, {QStringLiteral("png")});
    ok &= check(rar5.error.isEmpty() && rar5.images.size() == 3 &&
                    rar5.images[0].path == QStringLiteral("nested/page2.png") &&
                    rar5.images[1].path == QStringLiteral("nested/page10.png") &&
                    rar5.images[2].path == QStringLiteral("日本語/雪.png"),
                "RAR5 nested and UTF-8 member names list in natural order");
    ok &= check(decodedPixelMatches(rar5Path, QStringLiteral("nested/page2.png"),
                                    QColor(20, 60, 220)) &&
                    decodedPixelMatches(rar5Path, QStringLiteral("日本語/雪.png"),
                                        QColor(170, 50, 190)),
                "RAR5 members decode as real PNG images with expected pixels");
    ok &= check(recordReadTiming(rar5Path, rar5, QStringLiteral("rar5-stored")),
                "RAR5 first/middle/last member read samples complete");

    const auto solid = ketupaview::archive::listImages(solidPath, {QStringLiteral("png")});
    ok &= check(solid.error.isEmpty() && solid.images.size() == 3 &&
                    decodedPixelMatches(solidPath, QStringLiteral("nested/page10.png"),
                                        QColor(220, 30, 40)),
                "solid-compressed RAR5 preceding members and appended image pages decode");
    ok &= check(recordReadTiming(solidPath, solid, QStringLiteral("rar5-solid-compressed")),
                "solid RAR5 first/middle/last image read samples complete");

    const auto cbr = ketupaview::archive::listImages(cbrPath, {QStringLiteral("png")});
    ok &= check(cbr.error.isEmpty() && cbr.images.size() == 6 &&
                    cbr.images[0].path == QStringLiteral("nested/page1.png") &&
                    cbr.images[1].path == QStringLiteral("nested/page2.png") &&
                    cbr.images[2].path == QStringLiteral("nested/page3.png") &&
                    cbr.images[3].path == QStringLiteral("nested/page10.png") &&
                    cbr.images[4].path == QStringLiteral("nested/page11.png") &&
                    cbr.images[5].path == QStringLiteral("日本語/雪.png") &&
                    !hasEntry(cbr, QStringLiteral("../unsafe.png")),
                "CBR images list naturally, preserve Unicode, and reject traversal names");
    ok &= check(decodedPixelMatches(cbrPath, QStringLiteral("nested/page1.png"),
                                    QColor(20, 60, 220)) &&
                    decodedPixelMatches(cbrPath, QStringLiteral("nested/page3.png"),
                                        QColor(30, 190, 70)),
                "CBR image members decode using the existing image pipeline");
    const auto limited = ketupaview::archive::readImageEntry(
        cbrPath, QStringLiteral("nested/page2.png"), 1024 * 1024);
    ok &= check(limited.bytes.isEmpty() && limited.sizeLimitExceeded &&
                    !limited.error.isEmpty(),
                "CBR extraction enforces the configured uncompressed image limit");
    ok &= check(recordReadTiming(cbrPath, cbr, QStringLiteral("cbr-stored")),
                "CBR first/middle/last member read samples complete");

    std::vector<ketupaview::ui::NavigationPerfStage> backendStages;
    const quint64 backendObserver = ketupaview::ui::NavigationPerformance::subscribeObserver(
        [&backendStages](const ketupaview::ui::NavigationPerfEvent &event) {
            backendStages.push_back(event.stage);
        });
    (void)ketupaview::archive::readImageEntry(
        rar5Path, QStringLiteral("nested/page2.png"));
    (void)ketupaview::archive::readImageEntry(
        cbrPath, QStringLiteral("nested/page1.png"));
    ketupaview::ui::NavigationPerformance::unsubscribeObserver(backendObserver);
    ok &= check(std::count(backendStages.cbegin(), backendStages.cend(),
                           ketupaview::ui::NavigationPerfStage::ArchiveMemberRead) >= 2 &&
                    std::none_of(backendStages.cbegin(), backendStages.cend(), [](auto stage) {
                        return stage == ketupaview::ui::NavigationPerfStage::ZipMemberBackend;
                    }),
                "RAR and CBR reads use libarchive and never the ZIP-specific libzip path");

    const auto mediaPages = ketupaview::ui::archivePages(mediaPath, ketupaview::ui::imageFileExtensions());
    const auto mediaPage = [&mediaPages](const QString &path)
        -> const ketupaview::ImageReference * {
        const auto found = std::find_if(mediaPages.cbegin(), mediaPages.cend(),
            [&path](const auto &page) {
                return ketupaview::ui::fromUtf8Path(page.entryPath) == path;
            });
        return found == mediaPages.cend() ? nullptr : &*found;
    };
    const auto *gifPage = mediaPage(QStringLiteral("comic/animated.gif"));
    const auto *animatedWebPPage = mediaPage(QStringLiteral("comic/animated.webp"));
    const auto *stillWebPPage = mediaPage(QStringLiteral("comic/still.webp"));
    const auto gifDecode = gifPage == nullptr
        ? ketupaview::ui::ImageDecodeResult{}
        : ketupaview::ui::decodeImage(*gifPage, true);
    const auto animatedWebPDecode = animatedWebPPage == nullptr
        ? ketupaview::ui::ImageDecodeResult{}
        : ketupaview::ui::decodeImage(*animatedWebPPage, true);
    const auto stillWebPDecode = stillWebPPage == nullptr
        ? ketupaview::ui::ImageDecodeResult{}
        : ketupaview::ui::decodeImage(*stillWebPPage, true);
    ok &= check(!gifDecode.image.isNull(),
                "GIF image data decodes from CBR before the playback smoke test");
    ok &= check(animatedWebPDecode.error.isEmpty() && !animatedWebPDecode.image.isNull() &&
                    animatedWebPDecode.animated && !animatedWebPDecode.animationData.isEmpty() &&
                    stillWebPDecode.error.isEmpty() && !stillWebPDecode.image.isNull() &&
                    !stillWebPDecode.animated,
                "animated and still WebP retain their decoder behavior in CBR");

    const auto encryptedListing =
        ketupaview::archive::listImages(encryptedPath, {QStringLiteral("png")});
    const auto encryptedRead = ketupaview::archive::readImageEntry(
        encryptedPath, QStringLiteral("nested/encrypted.png"));
    const bool encryptedRejected = encryptedListing.images.empty() &&
                                   encryptedRead.bytes.isEmpty() &&
                                   !encryptedRead.error.isEmpty();
    if (!encryptedRejected) {
        QTextStream(stderr) << "RAR encrypted diagnostic listing=" << encryptedListing.images.size()
                            << " list_error=" << encryptedListing.error
                            << " bytes=" << encryptedRead.bytes.size()
                            << " read_error=" << encryptedRead.error << Qt::endl;
    }
    ok &= check(encryptedRejected,
                "encrypted RAR5 members are not exposed or extracted");

    const auto excessiveListing = ketupaview::archive::listImages(
        excessiveHeadersPath, {QStringLiteral("png")});
    const auto excessiveRead = ketupaview::archive::readImageEntry(
        excessiveHeadersPath, QStringLiteral("missing.png"));
    const bool excessiveHeadersRejected = excessiveListing.images.empty() &&
        excessiveListing.error.contains(QStringLiteral("too many entries"), Qt::CaseInsensitive) &&
        excessiveRead.bytes.isEmpty() &&
        excessiveRead.error.contains(QStringLiteral("too many entries"), Qt::CaseInsensitive);
    if (!excessiveHeadersRejected) {
        QTextStream(stderr) << "RAR header-limit diagnostic list=" << excessiveListing.images.size()
                            << " list_error=" << excessiveListing.error
                            << " read_bytes=" << excessiveRead.bytes.size()
                            << " read_error=" << excessiveRead.error << Qt::endl;
    }
    ok &= check(excessiveHeadersRejected,
                "RAR5 listing and member scans stop at the archive header-count limit");

    const QString uppercaseCbr = QDir(QCoreApplication::applicationDirPath())
                                     .filePath(QStringLiteral("uppercase-test.CBR"));
    QTemporaryDir temporary;
    const QString temporaryUppercaseCbr =
        temporary.filePath(QStringLiteral("uppercase-test.CBR"));
    ok &= check(ketupaview::archive::archiveFormatForPath(uppercaseCbr) ==
                    ketupaview::archive::ArchiveFormat::Cbr &&
                    QFile::copy(cbrPath, temporaryUppercaseCbr) &&
                    ketupaview::archive::listImages(temporaryUppercaseCbr,
                                                    {QStringLiteral("png")}).images.size() == 6,
                "uppercase CBR extensions are recognized case-insensitively");
    const QString temporaryUppercaseRar = temporary.filePath(QStringLiteral("archive-test.RAR"));
    ok &= check(ketupaview::archive::archiveFormatForPath(temporaryUppercaseRar) ==
                    ketupaview::archive::ArchiveFormat::Rar &&
                    QFile::copy(rar3Path, temporaryUppercaseRar) &&
                    ketupaview::archive::listImages(temporaryUppercaseRar,
                                                    {QStringLiteral("png")}).images.size() == 2,
                "uppercase RAR extensions are recognized case-insensitively");
    const QString unicodeOuterPath = temporary.filePath(QStringLiteral("日本語/漫画.CBR"));
    if (!QDir().mkpath(QFileInfo(unicodeOuterPath).absolutePath())) {
        return 2;
    }
    ok &= check(QFile::copy(cbrPath, unicodeOuterPath) &&
                    ketupaview::archive::listImages(unicodeOuterPath,
                                                    {QStringLiteral("png")}).images.size() == 6,
                "Unicode outer archive paths open without changing RAR/CBR routing");
    ok &= check(ketupaview::archive::collectionFormatTraceCode(
                    ketupaview::archive::ArchiveFormat::Zip) == 1 &&
                    ketupaview::archive::collectionFormatTraceCode(
                        ketupaview::archive::ArchiveFormat::Cbz) == 2 &&
                    ketupaview::archive::collectionFormatTraceCode(
                        ketupaview::archive::ArchiveFormat::SevenZip) == 3 &&
                    ketupaview::archive::collectionFormatTraceCode(
                        ketupaview::archive::ArchiveFormat::Rar) == 6 &&
                    ketupaview::archive::collectionFormatTraceCode(
                        ketupaview::archive::ArchiveFormat::Cbr) == 7,
                "RAR/CBR get distinct trace IDs without changing existing format IDs");

    const QString changedArchive = temporary.filePath(QStringLiteral("changed.rar"));
    const QString modifiedArchive = temporary.filePath(QStringLiteral("modified.rar"));
    ok &= check(QFile::copy(rar5Path, changedArchive), "RAR5 modification fixture is copied locally");
    auto stalePages = ketupaview::ui::archivePages(changedArchive, ketupaview::ui::imageFileExtensions());
    QFile modifiedFile(changedArchive);
    const bool changedTimestamp = modifiedFile.open(QIODevice::ReadWrite) &&
        modifiedFile.setFileTime(QDateTime::currentDateTimeUtc().addSecs(10),
                                 QFileDevice::FileModificationTime);
    modifiedFile.close();
    const auto staleDecode = stalePages.empty()
        ? ketupaview::ui::ImageDecodeResult{}
        : ketupaview::ui::decodeImage(stalePages.front(), true);
    ok &= check(changedTimestamp && staleDecode.image.isNull() &&
                    staleDecode.error.contains(QStringLiteral("Archive changed")),
                "archive revision changes between listing and decode fail safely");

    QFile malformed(temporary.filePath(QStringLiteral("malformed.rar")));
    const bool malformedWritten = malformed.open(QIODevice::WriteOnly) &&
        malformed.write(QByteArrayLiteral("Rar!\x1a\x07\x01\x00\x03")) == 9;
    malformed.close();
    const auto malformedListing = ketupaview::archive::listImages(
        malformed.fileName(), {QStringLiteral("png")});
    ok &= check(malformedWritten && malformedListing.images.empty(),
                "truncated RAR5 input fails without yielding image members");

    QTemporaryDir uiSettings;
    if (!uiSettings.isValid()) {
        return 2;
    }
    MainWindowSmokeTests window(nullptr, uiSettings.filePath(QStringLiteral("viewer.ini")));
    int smokeFailure = 0;
    std::vector<ketupaview::ui::NavigationPerfEvent> viewerTrace;
    QMutex viewerTraceMutex;
    const quint64 viewerTraceObserver =
        ketupaview::ui::NavigationPerformance::subscribeObserver(
            [&viewerTrace, &viewerTraceMutex](const auto &event) {
                QMutexLocker lock(&viewerTraceMutex);
                viewerTrace.push_back(event);
            });
    const bool viewerSmokePassed = window.rarArchiveSmokeTest(
        rar3Path, rar5Path, solidPath, cbrPath, &smokeFailure);
    ketupaview::ui::NavigationPerformance::unsubscribeObserver(viewerTraceObserver);
    int rarFormatEvents = 0;
    int cbrFormatEvents = 0;
    int imageCacheHits = 0;
    int imageCacheMisses = 0;
    int archiveListEvents = 0;
    int archiveReadEvents = 0;
    QMutexLocker traceLock(&viewerTraceMutex);
    for (const auto &event : viewerTrace) {
        using ketupaview::ui::NavigationPerfStage;
        if (event.stage == NavigationPerfStage::CollectionFormat && event.amount == 6) {
            ++rarFormatEvents;
        } else if (event.stage == NavigationPerfStage::CollectionFormat && event.amount == 7) {
            ++cbrFormatEvents;
        } else if (event.stage == NavigationPerfStage::ImageCacheHit) {
            ++imageCacheHits;
        } else if (event.stage == NavigationPerfStage::ImageCacheMiss) {
            ++imageCacheMisses;
        } else if (event.stage == NavigationPerfStage::ArchiveList) {
            ++archiveListEvents;
        } else if (event.stage == NavigationPerfStage::ArchiveMemberRead) {
            ++archiveReadEvents;
        }
    }
    QTextStream(stdout) << "RAR_TRACE rar_formats=" << rarFormatEvents
                        << " cbr_formats=" << cbrFormatEvents
                        << " archive_lists=" << archiveListEvents
                        << " archive_reads=" << archiveReadEvents
                        << " cache_hits=" << imageCacheHits
                        << " cache_misses=" << imageCacheMisses << Qt::endl;
    ok &= check(viewerSmokePassed,
                "RAR/CBR UI, CLI, page navigation, cache/prefetch, size errors, and DnD smoke flow");
    ok &= check(rarFormatEvents > 0 && cbrFormatEvents > 0 && archiveListEvents > 0 &&
                    archiveReadEvents > 0 && imageCacheHits > 0 && imageCacheMisses > 0,
                "navigation trace distinguishes RAR/CBR and records archive reads and cache activity");
    if (!ok) {
        QTextStream(stderr) << "RAR/CBR smoke failure step: " << smokeFailure << Qt::endl;
        return 1;
    }
    ok &= check(window.animationPlaybackSmokeTest(
                    fixturePath(QStringLiteral("animated.gif")), mediaPath,
                    QStringLiteral("comic/animated.gif")),
                "GIF animation plays from a CBR member as well as a file");
    ok &= check(window.animationPlaybackSmokeTest(
                    fixturePath(QStringLiteral("animated.webp")), mediaPath,
                    QStringLiteral("comic/animated.webp")),
                "WebP animation plays from a CBR member as well as a file");
    return 0;
}
