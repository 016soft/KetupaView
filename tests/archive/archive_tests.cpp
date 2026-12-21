#include "archive/archive_backend.h"
#include "archive/archive_password_session.h"
#include "core/cancellation.h"

#include "dialogs/archive_password_dialog.h"

#include "archive_test_fixtures.h"

#include "main_window_smoke_tests.h"
#include "image/image_decoder.h"
#include "image/video_page_loading.h"
#include "image/image_source_catalog.h"
#include "video/video_playback_controller.h"
#include "performance/navigation_performance.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QWidget>
#include <QCheckBox>
#include <QLineEdit>
#include <QTimeZone>
#include <QTemporaryDir>

#include <archive.h>
#include <archive_entry.h>
#include <zip.h>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace ketupaview::archive_test;

bool check(bool condition, const char *message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << std::endl;
        return false;
    }
    std::cout << "PASS: " << message << std::endl;
    return true;
}

// Writes a gzip-filtered tar (plain tar if gzip is unavailable). KetupaView
// must not decode either: tar is not a browsed format and stream filters are
// not registered, so external decompressor programs can never be selected.
bool writeFilteredTar(const QString &path, const QByteArray &memberBytes)
{
    struct archive *writer = archive_write_new();
    if (writer == nullptr) {
        return false;
    }
    bool success = archive_write_set_format_pax_restricted(writer) == ARCHIVE_OK;
    if (success) {
        archive_write_add_filter_gzip(writer);
    }
    const QByteArray nativePath = QFile::encodeName(path);
    success = success && archive_write_open_filename(writer, nativePath.constData()) == ARCHIVE_OK;
    struct archive_entry *entry = archive_entry_new();
    if (success && entry != nullptr) {
        archive_entry_set_pathname_utf8(entry, "page.png");
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, memberBytes.size());
        success = archive_write_header(writer, entry) == ARCHIVE_OK &&
                  archive_write_data(writer, memberBytes.constData(),
                                     static_cast<std::size_t>(memberBytes.size())) ==
                      memberBytes.size();
    } else {
        success = false;
    }
    archive_entry_free(entry);
    success = archive_write_close(writer) == ARCHIVE_OK && success;
    success = archive_write_free(writer) == ARCHIVE_OK && success;
    return success;
}

// Video members up to the in-memory limit are read into memory; larger ones,
// still within the entry limits, are extracted to a temporary file that is
// removed with its last owner. Both archive read paths take part: libzip for
// indexed ZIP members and libarchive for 7z.
bool largeArchiveVideosAreExtracted(const QString &directory)
{
    using ketupaview::archive_test::ZipItem;
    // Not a multiple of 65536 bytes: libarchive before 3.7.5 (Ubuntu 24.04 has
    // 3.7.2) misreads the member after a skipped first 7z member of such a
    // size (libarchive #2245), which is not what this test is about.
    QByteArray clip(64 * 1024 + 512, Qt::Uninitialized);
    for (qsizetype index = 0; index < clip.size(); ++index) {
        clip[index] = static_cast<char>((index * 131) % 251);
    }
    const QByteArray smallClip = clip.left(4 * 1024);
    const QString zipPath = QDir(directory).filePath(QStringLiteral("videos.cbz"));
    const QString sevenZipPath = QDir(directory).filePath(QStringLiteral("videos.7z"));
    const std::vector<ZipItem> items{{"clip.mp4", clip}, {"smallMember.mp4", smallClip}};
    bool ok = check(ketupaview::archive_test::writeZip(zipPath, items) &&
                        ketupaview::archive_test::write7Zip(sevenZipPath, items),
                    "video archive fixtures are written");
    constexpr std::int64_t InMemoryLimit = 16 * 1024;
    const QString tempDirectory = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const auto extractedFiles = [&tempDirectory] {
        return QDir(tempDirectory).entryList({QStringLiteral("ketupaview-video-*")}, QDir::Files);
    };
    const QStringList filesBefore = extractedFiles();
    for (const QString &archivePath : {zipPath, sevenZipPath}) {
        const auto pages = ketupaview::ui::archivePages(
            archivePath, ketupaview::ui::pageFormatsFor(true).extensions);
        const auto pageNamed = [&pages](const char *name) {
            const auto found = std::find_if(pages.cbegin(), pages.cend(), [name](const auto &page) {
                return page.entryPath == name;
            });
            return found == pages.cend() ? ketupaview::ImageReference{} : *found;
        };
        const ketupaview::ImageReference smallMember = pageNamed("smallMember.mp4");
        const ketupaview::ImageReference largeMember = pageNamed("clip.mp4");
        const bool zip = archivePath == zipPath;
        ok &= check(!smallMember.containerPath.empty() && !largeMember.containerPath.empty() &&
                        (!zip || largeMember.zipCentralDirectoryIndex >= 0),
                    "video members are listed");

        const auto inMemory = ketupaview::ui::loadVideoPage(smallMember, 0, InMemoryLimit);
        ok &= check(inMemory.error.isEmpty() && inMemory.videoData == smallClip &&
                        inMemory.videoFile == nullptr,
                    "a video member within the in-memory limit is read into memory");

        auto extracted = ketupaview::ui::loadVideoPage(largeMember, 0, InMemoryLimit);
        QString extractedPath;
        QByteArray extractedBytes;
        if (extracted.videoFile != nullptr) {
            extractedPath = extracted.videoFile->fileName();
            QFile file(extractedPath);
            if (file.open(QIODevice::ReadOnly)) {
                extractedBytes = file.readAll();
            }
        }
        ok &= check(extracted.error.isEmpty() && extracted.videoData.isEmpty() &&
                        extractedBytes == clip && extracted.videoFile != nullptr &&
                        extracted.videoFile->thread() == QCoreApplication::instance()->thread(),
                    "a larger video member is extracted to a temporary file");
        extracted.videoFile.reset();
        ok &= check(!extractedPath.isEmpty() && !QFileInfo::exists(extractedPath),
                    "the extracted file is removed with its last owner");

        const auto limited = ketupaview::ui::loadVideoPage(largeMember, InMemoryLimit, InMemoryLimit);
        ok &= check(!limited.error.isEmpty() && limited.archiveSizeLimitExceeded &&
                        limited.videoFile == nullptr,
                    "the archive entry limit still applies to extracted videos");

        const ketupaview::CancellationFlag cancelled = ketupaview::makeCancellationFlag();
        cancelled->store(true);
        const ketupaview::CancellationScope scope(cancelled);
        const auto cancelledLoad = ketupaview::ui::loadVideoPage(largeMember, 0, InMemoryLimit);
        ok &= check(cancelledLoad.image.isNull() && cancelledLoad.videoFile == nullptr,
                    "a cancelled extraction stops without a file");
    }
    ok &= check(extractedFiles() == filesBefore,
                "no extracted video file is left behind");

    // The video controller keeps an extracted file while the video is shown
    // and lets go of it when playback stops.
    auto file = std::make_shared<QTemporaryFile>(
        QDir(tempDirectory).filePath(QStringLiteral("ketupaview-video-XXXXXX.mp4")));
    const bool opened = file->open() && file->write(clip) == clip.size() && file->flush();
    const QString ownedPath = file->fileName();
    file->close();
    QWidget window;
    ketupaview::ui::VideoPlaybackController controller(&window, {});
    (void)controller.play({ketupaview::ui::toUtf8Path(zipPath), "clip.mp4"}, {}, file);
    file.reset();
    const bool keptWhileShown = QFileInfo::exists(ownedPath);
    controller.stop();
    ok &= check(opened && keptWhileShown && !QFileInfo::exists(ownedPath),
                "the video controller removes an extracted file when playback stops");
    return ok;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (app.arguments().size() == 3 &&
        app.arguments().at(1) == QStringLiteral("--write-gif-fixture")) {
        QFile fixture(app.arguments().at(2));
        const QByteArray bytes = animatedGifBytes();
        return fixture.open(QIODevice::WriteOnly) && fixture.write(bytes) == bytes.size()
                   ? 0
                   : 21;
    }
#ifdef KETUPAVIEW_HAS_WEBP
    if (app.arguments().size() == 3 &&
        app.arguments().at(1) == QStringLiteral("--write-webp-fixtures")) {
        return writeWebPFixtures(app.arguments().at(2)) ? 0 : 20;
    }
#endif
    if (app.arguments().size() == 3 &&
        app.arguments().at(1) == QStringLiteral("--export-7z-smoke-fixture")) {
        const QString root = QDir::cleanPath(app.arguments().at(2));
        const QString peer = QDir(root).filePath(QStringLiteral("z-folder"));
        const QByteArray page10 = pngBytes(Qt::red);
        const QByteArray page2 = pngBytes(Qt::blue);
        if (page10.isEmpty() || page2.isEmpty() || !QDir().mkpath(peer) ||
            !write7Zip(QDir(root).filePath(QStringLiteral("sample.7z")),
                       {{"nested/page10.png", page10}, {"nested/page2.png", page2}}) ||
            !writeZip(QDir(root).filePath(QStringLiteral("empty.cbz")), {}) ||
            !QImage(9, 6, QImage::Format_ARGB32).save(
                QDir(peer).filePath(QStringLiteral("page.png")))) {
            return 20;
        }
        return 0;
    }
    bool ok = true;
    ok &= check(ketupaview::archive::isAvailable(), "libarchive backend is enabled");

    QTemporaryDir temporaryDirectory;
    if (!temporaryDirectory.isValid()) {
        return 1;
    }
    const QString zipPath = temporaryDirectory.filePath(QStringLiteral("sample.zip"));
    const QByteArray page10 = pngBytes(Qt::red);
    const QByteArray page2 = pngBytes(Qt::blue);
    ok &= check(!page10.isEmpty() && !page2.isEmpty(), "PNG archive fixtures are generated");
    ok &= check(writeZip(zipPath, {{"nested/page10.png", page10},
                                  {"../outside.png", page10},
                                  {"nested/page2.png", page2},
                                  {"nested/page2.png", page10},
                                  {"nested/readme.txt", QByteArray("not an image")},
                                  {"nested/directory.png", {}, false, true},
                                  {"nested/link.png", QByteArray("page2.png"), true, false}}),
                "ZIP fixture is written through libarchive");

    const auto listing = ketupaview::archive::listImages(zipPath, {QStringLiteral("png")});
    ok &= check(listing.backendAvailable && listing.error.isEmpty() && listing.images.size() == 2,
                  "archive listing filters images, deduplicates names, rejects traversal, and skips links/directories");
    if (listing.images.size() == 2) {
        ok &= check(listing.images[0].path == QStringLiteral("nested/page2.png") &&
                        listing.images[1].path == QStringLiteral("nested/page10.png"),
                    "nested archive pages use natural order");
        ok &= check(listing.images[0].zipCentralDirectoryIndex == 2 &&
                        listing.images[1].zipCentralDirectoryIndex == 0,
                    "ZIP listing retains the physical central-directory identity of each first duplicate");
        const auto decodedBytes = ketupaview::archive::readImageEntry(zipPath, listing.images[0].path);
        QImage decoded;
        decoded.loadFromData(decodedBytes.bytes);
        ok &= check(decodedBytes.error.isEmpty() && decoded.size() == QSize(13, 7) &&
                        decoded.pixelColor(0, 0) == QColor(Qt::blue),
                    "selected archive entry is read on demand without extraction");
        const ketupaview::archive::ZipEntryLocator locator{
            listing.images[0].zipCentralDirectoryIndex, listing.archiveSizeBytes,
            listing.archiveModifiedTimeMs, listing.images[0].uncompressedSize,
            listing.images[0].modifiedTimeSeconds, listing.images[0].zipCrc32};
        std::vector<ketupaview::ui::NavigationPerfEvent> indexedEvents;
        const quint64 indexedObserver = ketupaview::ui::NavigationPerformance::subscribeObserver(
            [&indexedEvents](const auto &event) { indexedEvents.push_back(event); });
        const auto indexedOperation =
            ketupaview::ui::NavigationPerformance::beginOperation(false);
        ketupaview::archive::ReadResult indexedBytes;
        {
            ketupaview::ui::NavigationPerformance::OperationScope scope(indexedOperation);
            indexedBytes = ketupaview::archive::readImageEntry(
                zipPath, listing.images[0].path, locator);
        }
        ketupaview::ui::NavigationPerformance::unsubscribeObserver(indexedObserver);
        QImage indexedDecoded;
        indexedDecoded.loadFromData(indexedBytes.bytes);
        ok &= check(indexedBytes.error.isEmpty() && indexedBytes.bytes == page2 &&
                        indexedDecoded.pixelColor(0, 0) == QColor(Qt::blue),
                    "indexed read preserves the first duplicate member's exact bytes");
        const auto hasIndexedStage = [&indexedEvents](ketupaview::ui::NavigationPerfStage stage) {
            return std::any_of(indexedEvents.cbegin(), indexedEvents.cend(),
                               [stage](const auto &event) { return event.stage == stage; });
        };
        const bool indexedBackendReported = std::any_of(
            indexedEvents.cbegin(), indexedEvents.cend(), [](const auto &event) {
                return event.stage == ketupaview::ui::NavigationPerfStage::ZipMemberBackend &&
                       event.amount == 1;
            });
        const bool indexedTotalDurationReported = std::any_of(
            indexedEvents.cbegin(), indexedEvents.cend(), [](const auto &event) {
                return event.stage == ketupaview::ui::NavigationPerfStage::ArchiveMemberRead &&
                       event.durationNs > 0;
            });
        ok &= check(hasIndexedStage(ketupaview::ui::NavigationPerfStage::ZipIndexOpen) &&
                        hasIndexedStage(ketupaview::ui::NavigationPerfStage::ZipMemberLookup) &&
                        hasIndexedStage(ketupaview::ui::NavigationPerfStage::ZipMemberDataRead),
                    "indexed trace separates index open, member lookup and member data read");
        ok &= check(indexedTotalDurationReported,
                    "indexed trace records total member latency");
        ok &= check(indexedBackendReported,
                    "indexed trace records the selected backend enum");
        ok &= check(!hasIndexedStage(ketupaview::ui::NavigationPerfStage::ArchiveHeaderScan) &&
                        !hasIndexedStage(ketupaview::ui::NavigationPerfStage::ArchiveDataSkipCalls),
                    "indexed member read emits no member header scan or data skip");

        const ketupaview::archive::ZipEntryLocator wrongIdentity{
            listing.images[1].zipCentralDirectoryIndex, listing.archiveSizeBytes,
            listing.archiveModifiedTimeMs};
        const auto wrongIndexRead = ketupaview::archive::readImageEntry(
            zipPath, listing.images[0].path, wrongIdentity);
        ok &= check(wrongIndexRead.bytes.isEmpty() && !wrongIndexRead.error.isEmpty(),
                    "indexed read rejects an index whose normalized member identity differs");
        const ketupaview::archive::ZipEntryLocator staleRevision{
            listing.images[0].zipCentralDirectoryIndex, listing.archiveSizeBytes + 1,
            listing.archiveModifiedTimeMs};
        const auto staleIndexRead = ketupaview::archive::readImageEntry(
            zipPath, listing.images[0].path, staleRevision);
        ok &= check(staleIndexRead.bytes.isEmpty() && !staleIndexRead.error.isEmpty(),
                    "indexed read rejects an archive revision mismatch without fallback");
        const ketupaview::archive::ZipEntryLocator directoryLocator{
            5, listing.archiveSizeBytes, listing.archiveModifiedTimeMs};
        const auto directoryRead = ketupaview::archive::readImageEntry(
            zipPath, QStringLiteral("nested/directory.png"), directoryLocator);
        const ketupaview::archive::ZipEntryLocator linkLocator{
            6, listing.archiveSizeBytes, listing.archiveModifiedTimeMs};
        const auto linkRead = ketupaview::archive::readImageEntry(
            zipPath, QStringLiteral("nested/link.png"), linkLocator);
        ok &= check(directoryRead.bytes.isEmpty() && !directoryRead.error.isEmpty() &&
                        linkRead.bytes.isEmpty() && !linkRead.error.isEmpty(),
                    "indexed read rejects directory and symbolic-link members");
    }

    const QString revisionZipPath =
        temporaryDirectory.filePath(QStringLiteral("revision-snapshot.zip"));
    const QString replacementZipPath =
        temporaryDirectory.filePath(QStringLiteral("revision-replacement.zip"));
    const bool wroteRevisionFixtures = page2.size() == page10.size() &&
        writeZip(revisionZipPath, {{"nested/revision.png", page2}}, true) &&
        writeZip(replacementZipPath, {{"nested/revision.png", page10}}, true);
    const QDateTime fixedRevisionTime = QDateTime::fromMSecsSinceEpoch(
        1'700'000'000'123LL, QTimeZone::utc());
    const auto setGeneratedArchiveTime = [&fixedRevisionTime](const QString &path) {
        QFile file(path);
        const bool set = file.open(QIODevice::ReadWrite) &&
                         file.setFileTime(fixedRevisionTime,
                                          QFileDevice::FileModificationTime);
        file.close();
        return set;
    };
    const bool fixedOriginalTime = wroteRevisionFixtures &&
                                   setGeneratedArchiveTime(revisionZipPath);
    const bool fixedReplacementTime = wroteRevisionFixtures &&
                                      setGeneratedArchiveTime(replacementZipPath);
    const auto revisionListing = ketupaview::archive::listImages(
        revisionZipPath, {QStringLiteral("png")});
    QFile replacementFile(replacementZipPath);
    const bool openedReplacement = replacementFile.open(QIODevice::ReadOnly);
    const QByteArray replacementArchive = openedReplacement ? replacementFile.readAll()
                                                            : QByteArray();
    replacementFile.close();
    QFile replaceInPlace(revisionZipPath);
    const bool wroteReplacementBytes = openedReplacement &&
        replaceInPlace.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        replaceInPlace.write(replacementArchive) == replacementArchive.size();
    replaceInPlace.close();
    const bool replacedBytes = wroteReplacementBytes &&
                               setGeneratedArchiveTime(revisionZipPath);
    const QFileInfo replacedArchiveInfo(revisionZipPath);
    const auto unchangedMetadataRead = revisionListing.images.empty()
        ? ketupaview::archive::ReadResult{}
        : ketupaview::archive::readImageEntry(
              revisionZipPath, revisionListing.images.front().path,
              ketupaview::archive::ZipEntryLocator{
                  revisionListing.images.front().zipCentralDirectoryIndex,
                  revisionListing.archiveSizeBytes, revisionListing.archiveModifiedTimeMs,
                  revisionListing.images.front().uncompressedSize,
                  revisionListing.images.front().modifiedTimeSeconds,
                  revisionListing.images.front().zipCrc32});
    ok &= check(wroteRevisionFixtures && fixedOriginalTime && fixedReplacementTime &&
                    replacedBytes &&
                    replacedArchiveInfo.size() == revisionListing.archiveSizeBytes &&
                    replacedArchiveInfo.lastModified().toMSecsSinceEpoch() ==
                        revisionListing.archiveModifiedTimeMs &&
                    unchangedMetadataRead.bytes.isEmpty() &&
                    !unchangedMetadataRead.error.isEmpty(),
                "same-size/same-mtime ZIP replacement is rejected by listed member CRC identity");

    const QString separatorZipPath =
        temporaryDirectory.filePath(QStringLiteral("separator-duplicates.zip"));
    ok &= check(writeZip(separatorZipPath,
                         {{"nested\\variant.png", page10},
                          {"nested/variant.png", page2}}),
                "ZIP fixture with raw backslash and slash variants is generated");
    const auto separatorListing = ketupaview::archive::listImages(
        separatorZipPath, {QStringLiteral("png")});
    const auto separatorRead = separatorListing.images.empty()
        ? ketupaview::archive::ReadResult{}
        : ketupaview::archive::readImageEntry(
              separatorZipPath, separatorListing.images.front().path,
              ketupaview::archive::ZipEntryLocator{
                  separatorListing.images.front().zipCentralDirectoryIndex,
                  separatorListing.archiveSizeBytes, separatorListing.archiveModifiedTimeMs});
    ok &= check(separatorListing.error.isEmpty() && separatorListing.images.size() == 1 &&
                    separatorListing.images.front().path == QStringLiteral("nested/variant.png") &&
                    separatorListing.images.front().zipCentralDirectoryIndex == 0 &&
                    separatorRead.error.isEmpty() && separatorRead.bytes == page10,
                "normalized slash aliases retain and read the first physical ZIP member");

    const QString unicodeEntryPath = QString::fromUtf16(
        u"\u65e5\u672c\u8a9e/\u96ea\u3068\u732b \U0001F408 \u2013 caf\u00e9 (100%) [test].png");
    const QString unicodeZipAsciiPath = temporaryDirectory.filePath(QStringLiteral("unicode.zip"));
    const QString unicodeZipPath = temporaryDirectory.filePath(QString::fromUtf16(
        u"\u65e5\u672c\u8a9e \U0001F408.zip"));
    const bool wroteUnicodeZip = writeZip(unicodeZipAsciiPath,
                                          {{unicodeEntryPath.toUtf8(), page10}});
    ok &= check(wroteUnicodeZip,
                "UTF-8 ZIP member with Japanese/special path is written");
    const bool copiedUnicodeZip = wroteUnicodeZip && QFile::copy(unicodeZipAsciiPath, unicodeZipPath);
    ok &= check(copiedUnicodeZip,
                "ZIP file is copied to a Japanese/emoji outer filename");
    const auto unicodeListing = ketupaview::archive::listImages(
        unicodeZipPath, {QStringLiteral("png")});
    if (!unicodeListing.error.isEmpty()) {
        std::cerr << "UTF-8 listing error: " << unicodeListing.error.toUtf8().constData() << '\n';
    }
    ok &= check(unicodeListing.error.isEmpty() && unicodeListing.images.size() == 1 &&
                    unicodeListing.images.front().path == unicodeEntryPath,
                "ZIP UTF-8 path is converted without losing Japanese, emoji, or punctuation");
    const ketupaview::archive::ZipEntryLocator unicodeLocator{
        unicodeListing.images.empty() ? -1 : unicodeListing.images.front().zipCentralDirectoryIndex,
        unicodeListing.archiveSizeBytes, unicodeListing.archiveModifiedTimeMs,
        unicodeListing.images.empty() ? -1 : unicodeListing.images.front().uncompressedSize,
        unicodeListing.images.empty() ? -1 : unicodeListing.images.front().modifiedTimeSeconds,
        unicodeListing.images.empty() ? -1 : unicodeListing.images.front().zipCrc32};
    const auto unicodeBytes = ketupaview::archive::readImageEntry(
        unicodeZipPath, unicodeEntryPath, unicodeLocator);
    QImage unicodeDecoded;
    unicodeDecoded.loadFromData(unicodeBytes.bytes);
    ok &= check(unicodeBytes.error.isEmpty() && unicodeDecoded.size() == QSize(13, 7) &&
                    unicodeDecoded.pixelColor(0, 0) == QColor(Qt::red),
                "UTF-8 ZIP member is found and decoded using its exact Unicode path");

    // A generated 1x1 RGBA PNG wrapped by Python stdlib zipfile's ZIP_BZIP2 writer.
    const QByteArray bzipPng = QByteArray::fromHex(
        "89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c489"
        "0000000d49444154789c63f8cfc0f01f00050001ff89993d1d0000000049454e44ae426082");
    const QByteArray bzipArchive = QByteArray::fromHex(
        "504b03042e0000000c009d8b555d39610a6b75000000460000000f0000006e65737465642f"
        "627a69702e706e67425a6839314159265359b939de3100001e6ff4e3520212800236e15400"
        "480000401020002400014400c040a0005463464d18081919193d4da114f48d3d4f51ea003"
        "693234018eb3c2a26cc0048c000324b32685277794719c9ce5608a10abf4357ca110f8740"
        "454044696177245385090b939de310504b01022e002e0000000c009d8b555d39610a6b7500"
        "0000460000000f00000000000000000000008001000000006e65737465642f627a69702e706e"
        "67504b050600000000010001003d000000a20000000000");
    const QString bzipZipPath = temporaryDirectory.filePath(QStringLiteral("bzip-member.zip"));
    QFile bzipFixture(bzipZipPath);
    const bool wroteBzipFixture = bzipFixture.open(QIODevice::WriteOnly) &&
                                  bzipFixture.write(bzipArchive) == bzipArchive.size();
    bzipFixture.close();
    ok &= check(wroteBzipFixture,
                "generated ZIP BZIP2 compatibility fixture is written locally");
    const auto bzipListing = ketupaview::archive::listImages(
        bzipZipPath, {QStringLiteral("png")});
    std::vector<ketupaview::ui::NavigationPerfEvent> bzipEvents;
    const quint64 bzipObserver = ketupaview::ui::NavigationPerformance::subscribeObserver(
        [&bzipEvents](const auto &event) { bzipEvents.push_back(event); });
    const auto bzipOperation = ketupaview::ui::NavigationPerformance::beginOperation(false);
    ketupaview::archive::ReadResult bzipRead;
    if (!bzipListing.images.empty()) {
        ketupaview::ui::NavigationPerformance::OperationScope scope(bzipOperation);
        bzipRead = ketupaview::archive::readImageEntry(
            bzipZipPath, bzipListing.images.front().path,
            ketupaview::archive::ZipEntryLocator{
                bzipListing.images.front().zipCentralDirectoryIndex,
                bzipListing.archiveSizeBytes, bzipListing.archiveModifiedTimeMs,
                bzipListing.images.front().uncompressedSize,
                bzipListing.images.front().modifiedTimeSeconds,
                bzipListing.images.front().zipCrc32});
    }
    ketupaview::ui::NavigationPerformance::unsubscribeObserver(bzipObserver);
    const bool bzipFallbackObserved = std::any_of(
        bzipEvents.cbegin(), bzipEvents.cend(), [](const auto &event) {
            return event.stage == ketupaview::ui::NavigationPerfStage::ZipMemberFallback &&
                   event.amount == 2;
        });
    const bool bzipNeedsFallback = zip_compression_method_supported(ZIP_CM_BZIP2, 0) == 0;
    ok &= check(!bzipListing.images.empty() && bzipRead.error.isEmpty() &&
                    bzipRead.bytes == bzipPng && bzipFallbackObserved == bzipNeedsFallback,
                "ZIP BZIP2 reads preserve bytes using indexed libzip or the narrow libarchive compatibility fallback");

    // Generated by Python stdlib zipfile's ZIP_LZMA writer around the same PNG.
    const QByteArray lzmaArchive = QByteArray::fromHex(
        "504b03043f0002000e00b78b555d39610a6b51000000460000000f0000006e65737465642f"
        "6c7a6d612e706e67090405005d0000800000449405c47a27f6f7ee898e509088b3aad550209"
        "63377fa5e9c0f25cbd0622fec74d3ea18fc369a43fd8248acd65dc689ea8a75008f74d25e"
        "ab17b35620148bf0bc471ffd440c00504b01023f003f0002000e00b78b555d39610a6b5100"
        "0000460000000f00000000000000000000008001000000006e65737465642f6c7a6d612e706e"
        "67504b050600000000010001003d0000007e0000000000");
    const QString lzmaZipPath = temporaryDirectory.filePath(QStringLiteral("lzma-member.zip"));
    QFile lzmaFixture(lzmaZipPath);
    const bool wroteLzmaFixture = lzmaFixture.open(QIODevice::WriteOnly) &&
                                  lzmaFixture.write(lzmaArchive) == lzmaArchive.size();
    lzmaFixture.close();
    const auto lzmaListing = ketupaview::archive::listImages(
        lzmaZipPath, {QStringLiteral("png")});
    std::vector<ketupaview::ui::NavigationPerfEvent> lzmaEvents;
    const quint64 lzmaObserver = ketupaview::ui::NavigationPerformance::subscribeObserver(
        [&lzmaEvents](const auto &event) { lzmaEvents.push_back(event); });
    const auto lzmaOperation = ketupaview::ui::NavigationPerformance::beginOperation(false);
    ketupaview::archive::ReadResult lzmaRead;
    if (!lzmaListing.images.empty()) {
        ketupaview::ui::NavigationPerformance::OperationScope scope(lzmaOperation);
        lzmaRead = ketupaview::archive::readImageEntry(
            lzmaZipPath, lzmaListing.images.front().path,
            ketupaview::archive::ZipEntryLocator{
                lzmaListing.images.front().zipCentralDirectoryIndex,
                lzmaListing.archiveSizeBytes, lzmaListing.archiveModifiedTimeMs,
                lzmaListing.images.front().uncompressedSize,
                lzmaListing.images.front().modifiedTimeSeconds,
                lzmaListing.images.front().zipCrc32});
    }
    ketupaview::ui::NavigationPerformance::unsubscribeObserver(lzmaObserver);
    const bool lzmaFallbackObserved = std::any_of(
        lzmaEvents.cbegin(), lzmaEvents.cend(), [](const auto &event) {
            return event.stage == ketupaview::ui::NavigationPerfStage::ZipMemberFallback &&
                   event.amount == 2;
        });
    const bool lzmaIndexedBackendObserved = std::any_of(
        lzmaEvents.cbegin(), lzmaEvents.cend(), [](const auto &event) {
            return event.stage == ketupaview::ui::NavigationPerfStage::ZipMemberBackend &&
                   event.amount == 1;
        });
    const bool lzmaLibarchiveBackendObserved = std::any_of(
        lzmaEvents.cbegin(), lzmaEvents.cend(), [](const auto &event) {
            return event.stage == ketupaview::ui::NavigationPerfStage::ZipMemberBackend &&
                   event.amount == 2;
        });
    // Native distro libzip may support LZMA; controlled builds may not.
    // Both paths must preserve the data. A supported decoder uses libzip
    // directly, while unsupported methods require the libarchive fallback.
    const bool lzmaNeedsFallback = zip_compression_method_supported(ZIP_CM_LZMA, 0) == 0;
    const bool lzmaBackendMatches = lzmaNeedsFallback
        ? lzmaLibarchiveBackendObserved && !lzmaIndexedBackendObserved
        : lzmaIndexedBackendObserved && !lzmaLibarchiveBackendObserved;
    const bool lzmaDecoded = wroteLzmaFixture && !lzmaListing.images.empty() &&
                             lzmaRead.error.isEmpty() && lzmaRead.bytes == bzipPng;
    if (!lzmaDecoded || !lzmaBackendMatches ||
        lzmaFallbackObserved != lzmaNeedsFallback) {
        std::cerr << "ZIP LZMA diagnostics: libzip decoder available="
                  << (!lzmaNeedsFallback) << ", listing count=" << lzmaListing.images.size()
                  << ", decoded bytes=" << lzmaRead.bytes.size()
                  << ", expected bytes=" << bzipPng.size()
                  << ", indexed backend=" << lzmaIndexedBackendObserved
                  << ", libarchive backend=" << lzmaLibarchiveBackendObserved
                  << ", fallback observed=" << lzmaFallbackObserved
                  << ", error=" << lzmaRead.error.toUtf8().constData() << '\n';
    }
    ok &= check(lzmaDecoded, "ZIP LZMA reads preserve the exact image bytes");
    ok &= check(lzmaBackendMatches && lzmaFallbackObserved == lzmaNeedsFallback,
                "ZIP LZMA uses indexed libzip when supported, otherwise the explicit libarchive fallback");

    const QString encryptedZipPath =
        temporaryDirectory.filePath(QStringLiteral("encrypted-member.zip"));
    const QString encryptedPeerZipPath =
        temporaryDirectory.filePath(QStringLiteral("encrypted-peer.cbz"));
    const QByteArray testPassword = QByteArrayLiteral("synthetic-test-only");
    const bool wroteEncryptedZip = writeEncryptedZip(
        encryptedZipPath, QByteArrayLiteral("nested/encrypted.png"), page2);
    const bool wroteEncryptedPeer = writeEncryptedZip(
        encryptedPeerZipPath, QByteArrayLiteral("another/page.png"), page10);
    const auto encryptedListing = ketupaview::archive::listImages(
        encryptedZipPath, {QStringLiteral("png")});
    const auto encryptedPeerListing = ketupaview::archive::listImages(
        encryptedPeerZipPath, {QStringLiteral("png")});
    const ketupaview::archive::ZipEntryLocator encryptedLocator{
        0, encryptedListing.archiveSizeBytes, encryptedListing.archiveModifiedTimeMs};
    const ketupaview::archive::ZipEntryLocator peerLocator{
        0, encryptedPeerListing.archiveSizeBytes, encryptedPeerListing.archiveModifiedTimeMs};
    const auto readEncrypted = [&] {
        return ketupaview::archive::readImageEntry(
            encryptedZipPath, QStringLiteral("nested/encrypted.png"), encryptedLocator);
    };
    const auto readPeer = [&] {
        return ketupaview::archive::readImageEntry(
            encryptedPeerZipPath, QStringLiteral("another/page.png"), peerLocator);
    };
    ketupaview::archive::clearArchivePasswords();
    const auto initiallyLocked = readEncrypted();
    ok &= check(wroteEncryptedZip && wroteEncryptedPeer &&
                    encryptedListing.error.isEmpty() && encryptedPeerListing.error.isEmpty() &&
                    encryptedListing.images.size() == 1 &&
                    encryptedPeerListing.images.size() == 1 &&
                    initiallyLocked.passwordRequired && initiallyLocked.bytes.isEmpty(),
                "encrypted ZIP and CBZ members are listed and require a password");

    ketupaview::archive::submitArchivePassword(
        encryptedZipPath, QByteArrayLiteral("incorrect"), true, true);
    const auto wrongPassword = readEncrypted();
    ok &= check(wrongPassword.passwordRequired && wrongPassword.bytes.isEmpty() &&
                    ketupaview::archive::archivePasswordCandidates(encryptedPeerZipPath).isEmpty(),
                "incorrect ZIP passwords are rejected and never remembered");
    ketupaview::archive::submitArchivePassword(
        encryptedZipPath, testPassword, true, true);
    const auto unlocked = readEncrypted();
    const auto reused = readPeer();
    ok &= check(unlocked.error.isEmpty() && unlocked.bytes == page2 &&
                    reused.error.isEmpty() && reused.bytes == page10,
                "verified ZIP password automatically unlocks a different CBZ");

    ketupaview::archive::clearArchivePasswords();
    ketupaview::archive::submitArchivePassword(encryptedZipPath, testPassword, true, false);
    const auto notSharedRead = readEncrypted();
    ok &= check(notSharedRead.error.isEmpty() &&
                    ketupaview::archive::archivePasswordCandidates(encryptedPeerZipPath).isEmpty() &&
                    readPeer().passwordRequired,
                "unchecked automatic reuse keeps the password local to its archive");

    ketupaview::archive::clearArchivePasswords();
    ketupaview::archive::submitArchivePassword(encryptedZipPath, testPassword, false, true);
    const auto temporaryRead = readEncrypted();
    ketupaview::archive::forgetUnrememberedArchivePasswordsExcept(encryptedPeerZipPath);
    ok &= check(temporaryRead.error.isEmpty() &&
                    ketupaview::archive::archivePasswordCandidates(encryptedZipPath).isEmpty() &&
                    readEncrypted().passwordRequired,
                "unchecked remember discards the password after leaving the archive");

    const QString differentZipPath =
        temporaryDirectory.filePath(QStringLiteral("different-password.zip"));
    const bool wroteDifferent = writeEncryptedZip(
        differentZipPath, QByteArrayLiteral("another/page.png"), page10,
        ZIP_EM_TRAD_PKWARE, QByteArrayLiteral("different-test-only"));
    const auto differentListing = ketupaview::archive::listImages(
        differentZipPath, {QStringLiteral("png")});
    const ketupaview::archive::ZipEntryLocator differentLocator{
        0, differentListing.archiveSizeBytes, differentListing.archiveModifiedTimeMs};
    ketupaview::archive::clearArchivePasswords();
    ketupaview::archive::submitArchivePassword(encryptedZipPath, testPassword, true, true);
    const auto firstVerified = readEncrypted();
    ketupaview::archive::submitArchivePassword(
        differentZipPath, QByteArrayLiteral("different-test-only"), true, true);
    const auto secondVerified = ketupaview::archive::readImageEntry(
        differentZipPath, QStringLiteral("another/page.png"), differentLocator);
    const auto multiplePasswords = ketupaview::archive::archivePasswordCandidates(
        encryptedPeerZipPath);
    ok &= check(wroteDifferent && firstVerified.error.isEmpty() &&
                    secondVerified.error.isEmpty() && multiplePasswords.size() == 2 &&
                    readPeer().bytes == page10,
                "all verified passwords are tried on subsequent encrypted archives");

    const bool aesAvailable = zip_encryption_method_supported(ZIP_EM_AES_256, 0) &&
                              zip_encryption_method_supported(ZIP_EM_AES_256, 1);
    if (aesAvailable) {
        const QString aesPath = temporaryDirectory.filePath(QStringLiteral("encrypted-aes.zip"));
        const bool wroteAes = writeEncryptedZip(
            aesPath, QByteArrayLiteral("aes/page.png"), page2, ZIP_EM_AES_256,
            QByteArrayLiteral("aes-test-only"));
        const auto aesListing = ketupaview::archive::listImages(
            aesPath, {QStringLiteral("png")});
        ketupaview::archive::clearArchivePasswords();
        ketupaview::archive::submitArchivePassword(
            aesPath, QByteArrayLiteral("aes-test-only"), true, true);
        const auto aesRead = ketupaview::archive::readImageEntry(
            aesPath, QStringLiteral("aes/page.png"),
            ketupaview::archive::ZipEntryLocator{
                0, aesListing.archiveSizeBytes, aesListing.archiveModifiedTimeMs});
        ok &= check(wroteAes && aesListing.images.size() == 1 &&
                        aesRead.error.isEmpty() && aesRead.bytes == page2,
                    "AES-256 encrypted ZIP extracts with a verified password");
    } else {
        std::cout << "SKIP: libzip lacks AES-256 encryption/decryption" << std::endl;
    }
    ketupaview::archive::clearArchivePasswords();

    ArchivePasswordDialog passwordDialog(QStringLiteral("example.zip"), false);
    const auto passwordFields = passwordDialog.findChildren<QLineEdit *>();
    const auto checkboxes = passwordDialog.findChildren<QCheckBox *>();
    ok &= check(passwordFields.size() == 1 && checkboxes.size() == 3 &&
                    passwordFields.front()->echoMode() == QLineEdit::Password &&
                    !checkboxes.at(0)->isChecked() &&
                    checkboxes.at(1)->isChecked() && checkboxes.at(2)->isChecked(),
                "password dialog hides password and defaults both session options to on");
    if (passwordFields.size() == 1 && checkboxes.size() == 3) {
        checkboxes.at(0)->setChecked(true);
        ok &= check(passwordFields.front()->echoMode() == QLineEdit::Normal,
                    "show password checkbox reveals the input");
        checkboxes.at(1)->setChecked(false);
        ok &= check(!checkboxes.at(2)->isEnabled(),
                    "turning off remember disables automatic password reuse");
    }

    const QString rarPath = QDir(QCoreApplication::applicationDirPath()).filePath(
        QStringLiteral("test_read_format_rar.rar"));
    const auto rarListing = ketupaview::archive::listImages(rarPath, {QStringLiteral("txt")});
    ok &= check(rarListing.error.isEmpty() && rarListing.images.size() == 2,
                "libarchive reads the upstream RAR fixture and lists regular nested entries");
    if (rarListing.images.size() == 2) {
        const auto rarBytes = ketupaview::archive::readImageEntry(rarPath,
                                                                  QStringLiteral("test.txt"));
        ok &= check(rarBytes.error.isEmpty() && rarBytes.bytes == QByteArray("test text document\r\n"),
                    "libarchive reads a selected RAR member without extraction");
    }

    const QString disguisedTarPath =
        temporaryDirectory.filePath(QStringLiteral("disguised-tar.cbr"));
    ok &= check(writeFilteredTar(disguisedTarPath, page2),
                "filtered tar fixture is created through libarchive's writer");
    const auto disguisedTarListing =
        ketupaview::archive::listImages(disguisedTarPath, {QStringLiteral("png")});
    const auto disguisedTarRead =
        ketupaview::archive::readImageEntry(disguisedTarPath, QStringLiteral("page.png"));
    ok &= check(disguisedTarListing.images.empty() && !disguisedTarListing.error.isEmpty() &&
                    disguisedTarRead.bytes.isEmpty() && !disguisedTarRead.error.isEmpty(),
                "libarchive rejects formats and stream filters KetupaView does not browse");

    const QString sevenZipPath = temporaryDirectory.filePath(QStringLiteral("sample.7z"));
    ok &= check(write7Zip(sevenZipPath, {{"nested/page10.png", page10},
                                        {"nested/page2.png", page2}}),
                "7z image fixture is created through libarchive's 7zip writer");
    const auto sevenZipListing = ketupaview::archive::listImages(sevenZipPath,
                                                                 {QStringLiteral("png")});
    ok &= check(sevenZipListing.error.isEmpty() && sevenZipListing.images.size() == 2 &&
                    sevenZipListing.images[0].path == QStringLiteral("nested/page2.png") &&
                    sevenZipListing.images[1].path == QStringLiteral("nested/page10.png"),
                "libarchive 7z backend lists nested images in natural order");
    if (sevenZipListing.images.size() == 2) {
        const auto bytes = ketupaview::archive::readImageEntry(sevenZipPath,
                                                               sevenZipListing.images[0].path);
        QImage decoded;
        decoded.loadFromData(bytes.bytes);
        ok &= check(bytes.error.isEmpty() && decoded.pixelColor(0, 0) == QColor(Qt::blue),
                    "libarchive 7z backend reads image data on demand");
    }

    const auto sizeLimited = ketupaview::archive::readImageEntry(zipPath,
                                                                  QStringLiteral("nested/page2.png"), 8);
    ok &= check(sizeLimited.bytes.isEmpty() && !sizeLimited.error.isEmpty() &&
                    sizeLimited.sizeLimitExceeded,
                "archive image read enforces the caller size limit");
    const ketupaview::archive::ZipEntryLocator page2Locator{
        listing.images.empty() ? -1 : listing.images.front().zipCentralDirectoryIndex,
        listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
        listing.images.empty() ? -1 : listing.images.front().uncompressedSize,
        listing.images.empty() ? -1 : listing.images.front().modifiedTimeSeconds,
        listing.images.empty() ? -1 : listing.images.front().zipCrc32};
    const auto indexedSizeLimited = ketupaview::archive::readImageEntry(
        zipPath, QStringLiteral("nested/page2.png"), page2Locator, 8);
    ok &= check(indexedSizeLimited.bytes.isEmpty() && !indexedSizeLimited.error.isEmpty() &&
                    indexedSizeLimited.sizeLimitExceeded,
                "indexed archive image read enforces the caller size limit");
    const auto unlimitedRead = ketupaview::archive::readImageEntry(
        zipPath, QStringLiteral("nested/page2.png"), 0);
    ok &= check(unlimitedRead.error.isEmpty() && unlimitedRead.bytes == page2,
                "zero archive-entry limit disables the application-level size cap");
    const auto indexedUnlimitedRead = ketupaview::archive::readImageEntry(
        zipPath, QStringLiteral("nested/page2.png"), page2Locator, 0);
    ok &= check(indexedUnlimitedRead.error.isEmpty() && indexedUnlimitedRead.bytes == page2,
                "indexed read honors the zero-limit unlimited policy");

    const QString crcPath = temporaryDirectory.filePath(QStringLiteral("bad-crc.zip"));
    ok &= check(writeZip(crcPath, {{"nested/crc.png", page10}}, true) &&
                    corruptStoredMemberPayload(crcPath, page10),
                "stored ZIP fixture is generated and its member payload is corrupted");
    const auto crcListing = ketupaview::archive::listImages(crcPath, {QStringLiteral("png")});
    const auto crcRead = crcListing.images.empty()
        ? ketupaview::archive::ReadResult{}
        : ketupaview::archive::readImageEntry(
              crcPath, crcListing.images.front().path,
              ketupaview::archive::ZipEntryLocator{
                  crcListing.images.front().zipCentralDirectoryIndex,
                  crcListing.archiveSizeBytes, crcListing.archiveModifiedTimeMs,
                  crcListing.images.front().uncompressedSize,
                  crcListing.images.front().modifiedTimeSeconds,
                  crcListing.images.front().zipCrc32});
    ok &= check(crcRead.bytes.isEmpty() && !crcRead.error.isEmpty(),
                "indexed ZIP read rejects corrupted member data/CRC without returning partial bytes");
    const auto missing = ketupaview::archive::readImageEntry(zipPath, QStringLiteral("missing.png"));
    ok &= check(missing.bytes.isEmpty() && !missing.error.isEmpty(),
                "missing archive entry produces a controlled error");

    const QString emptyPath = temporaryDirectory.filePath(QStringLiteral("empty.cbz"));
    ok &= check(writeZip(emptyPath, {}), "empty CBZ-compatible ZIP fixture is written");
    const auto emptyListing = ketupaview::archive::listImages(emptyPath, {QStringLiteral("png")});
    ok &= check(emptyListing.error.isEmpty() && emptyListing.images.empty(),
                "empty archives are distinguished from corrupt archives");

    const QString corruptPath = temporaryDirectory.filePath(QStringLiteral("corrupt.zip"));
    QFile corruptFile(corruptPath);
    ok &= check(corruptFile.open(QIODevice::WriteOnly) && corruptFile.write("not a zip") == 9,
                "corrupt archive fixture is written");
    corruptFile.close();
    const auto corruptListing = ketupaview::archive::listImages(corruptPath, {QStringLiteral("png")});
    ok &= check(!corruptListing.error.isEmpty(), "corrupt archive returns a controlled error");

    const QString viewerDirectory = temporaryDirectory.filePath(QStringLiteral("viewer"));
    const QString viewerArchivePath = QDir(viewerDirectory).filePath(QStringLiteral("sample.cbz"));
    const QString sizeLimitDirectory = temporaryDirectory.filePath(QStringLiteral("size-limit"));
    const QString sizeLimitArchivePath = QDir(sizeLimitDirectory).filePath(
        QStringLiteral("size-limit.cbz"));
    const QString viewerEmptyPath = QDir(viewerDirectory).filePath(QStringLiteral("empty.cbz"));
    const QString peerDirectory = QDir(viewerDirectory).filePath(QStringLiteral("z-folder"));
    ok &= check(QDir().mkpath(viewerDirectory) &&
                    writeZip(viewerArchivePath, {{"nested/page10.png", page10},
                                                 {"nested/page2.png", page2}}) &&
                    QDir().mkpath(sizeLimitDirectory) && writeZip(sizeLimitArchivePath,
                             {{"nested/page1.png", page2},
                              {"nested/page2.png", page2 + QByteArray(1024 * 1024, 'x')},
                              {"nested/page3.png", page10},
                              {"nested/page4.png", QByteArray("not an image")},
                              {"nested/page5.png", page2}}) &&
                    writeZip(viewerEmptyPath, {}),
                "viewer CBZ, size-limit, and empty archive fixtures are written");
    ok &= check(QDir().mkpath(peerDirectory) &&
                    QImage(9, 6, QImage::Format_ARGB32).save(
                        QDir(peerDirectory).filePath(QStringLiteral("page.png"))),
                "peer image-folder fixture is created");

    MainWindowSmokeTests window(nullptr, temporaryDirectory.filePath(QStringLiteral("archive-settings.ini")));
    const QString dragDropImagePath = temporaryDirectory.filePath(QStringLiteral("drag-drop.png"));
    ok &= check(QImage::fromData(page2).save(dragDropImagePath),
                "regular image drag-and-drop fixture is written");
    ok &= check(window.dragDropSmokeTest(dragDropImagePath, {}),
                "drag-and-drop opens a regular image on both canvas and window");
    int archiveSmokeFailureStep = 0;
    const bool archiveSmokePassed =
        window.archiveSmokeTest(viewerArchivePath, viewerEmptyPath, &archiveSmokeFailureStep);
    if (!archiveSmokePassed) {
        std::cerr << "archive navigation smoke failure step: " << archiveSmokeFailureStep << '\n';
    }
    ok &= check(archiveSmokePassed,
                "viewer navigates archive pages and mixed folder/archive collections in both directions");
    int sizeLimitSmokeFailureStep = 0;
    const bool sizeLimitSmokePassed =
        window.archiveSizeLimitSmokeTest(sizeLimitArchivePath, &sizeLimitSmokeFailureStep);
    if (!sizeLimitSmokePassed) {
        std::cerr << "archive size-limit smoke failure step: " << sizeLimitSmokeFailureStep << '\n';
    }
    ok &= check(sizeLimitSmokePassed,
                "an oversized archive image warns without trapping navigation from later pages");
    ok &= check(window.dragDropSmokeTest(unicodeZipPath, unicodeEntryPath),
                "drag-and-drop opens a Unicode-named ZIP and its Unicode image member");

    const QString sevenZipViewerDirectory = temporaryDirectory.filePath(QStringLiteral("viewer-7z"));
    const QString sevenZipViewerPath = QDir(sevenZipViewerDirectory).filePath(
        QStringLiteral("sample.7z"));
    const QString sevenZipEmptyPath = QDir(sevenZipViewerDirectory).filePath(
        QStringLiteral("empty.cbz"));
    const QString sevenZipPeer = QDir(sevenZipViewerDirectory).filePath(QStringLiteral("z-folder"));
    ok &= check(QDir().mkpath(sevenZipViewerDirectory) &&
                    write7Zip(sevenZipViewerPath, {{"nested/page10.png", page10},
                                                   {"nested/page2.png", page2}}) &&
                    writeZip(sevenZipEmptyPath, {}) && QDir().mkpath(sevenZipPeer) &&
                    QImage(9, 6, QImage::Format_ARGB32).save(
                        QDir(sevenZipPeer).filePath(QStringLiteral("page.png"))),
                "7z viewer and peer-folder fixtures are prepared");
    ok &= check(window.archiveSmokeTest(sevenZipViewerPath, sevenZipEmptyPath),
                "viewer opens 7z, navigates pages and collections, and handles an empty archive");

    const QByteArray animatedGif = animatedGifBytes();
    const QString animatedGifPath = QDir(viewerDirectory).filePath(QStringLiteral("animated.gif"));
    const QString animatedGifArchivePath =
        QDir(viewerDirectory).filePath(QStringLiteral("animated.zip"));
    QFile animatedGifFile(animatedGifPath);
    ok &= check(animatedGifFile.open(QIODevice::WriteOnly) &&
                    animatedGifFile.write(animatedGif) == animatedGif.size(),
                "two-frame GIF fixture is written");
    animatedGifFile.close();
    ok &= check(writeZip(animatedGifArchivePath,
                         {{"nested/animated.gif", animatedGif}}),
                "two-frame GIF archive fixture is written");
    ok &= check(window.animationPlaybackSmokeTest(animatedGifPath, animatedGifArchivePath,
                                                   QStringLiteral("nested/animated.gif")),
                "viewer recognizes and plays GIFs from files and archive entries");

    const QString stillWebPSource = QDir(QCoreApplication::applicationDirPath()).filePath(
        QStringLiteral("still.webp"));
    QFile stillWebPSourceFile(stillWebPSource);
    const bool openedStillWebP = stillWebPSourceFile.open(QIODevice::ReadOnly);
    const QByteArray stillWebP = openedStillWebP ? stillWebPSourceFile.readAll() : QByteArray();
    const QString stillWebPPath = QDir(viewerDirectory).filePath(QStringLiteral("still.webp"));
    const QString stillWebPArchivePath =
        QDir(viewerDirectory).filePath(QStringLiteral("still-webp.zip"));
    ok &= check(openedStillWebP && !stillWebP.isEmpty() &&
                    QFile::copy(stillWebPSource, stillWebPPath),
                "still WebP fixture is available for file decoding");
    ok &= check(writeZip(stillWebPArchivePath, {{"nested/still.webp", stillWebP}}),
                "still WebP archive fixture is written");
    ok &= check(window.dragDropSmokeTest(stillWebPPath),
                "viewer recognizes and opens ordinary WebP files");
    ok &= check(window.dragDropSmokeTest(stillWebPArchivePath,
                                          QStringLiteral("nested/still.webp")),
                "viewer recognizes and opens ordinary WebP archive entries");

    const QString animatedWebPSource = QDir(QCoreApplication::applicationDirPath()).filePath(
        QStringLiteral("animated.webp"));
    QFile webpSourceFile(animatedWebPSource);
    const bool openedWebPFixture = webpSourceFile.open(QIODevice::ReadOnly);
    const QByteArray animatedWebP = openedWebPFixture ? webpSourceFile.readAll() : QByteArray();
    const QString animatedWebPPath = QDir(viewerDirectory).filePath(QStringLiteral("animated.webp"));
    const QString animatedWebPArchivePath =
        QDir(viewerDirectory).filePath(QStringLiteral("animated-webp.zip"));
    ok &= check(openedWebPFixture && !animatedWebP.isEmpty() &&
                    QFile::copy(animatedWebPSource, animatedWebPPath),
                "animated WebP fixture is available for the standalone viewer test");
    ok &= check(writeZip(animatedWebPArchivePath,
                         {{"nested/animated.webp", animatedWebP}}),
                "animated WebP archive fixture is written");
    ok &= check(window.animationPlaybackSmokeTest(animatedWebPPath, animatedWebPArchivePath,
                                                   QStringLiteral("nested/animated.webp")),
                "viewer recognizes and plays WebP animations from files and archive entries");

    // Listing and member reads run on pool workers that must finish before
    // the viewer can exit. Once their owner cancels, the archive loops stop
    // at the next entry or block instead of finishing the whole archive.
    {
        QTemporaryDir cancelDirectory;
        const QString cancelZip = cancelDirectory.filePath(QStringLiteral("cancel.zip"));
        const QString cancel7z = cancelDirectory.filePath(QStringLiteral("cancel.7z"));
        const QByteArray cancelPage = pngBytes(Qt::green);
        const bool wroteCancelFixtures =
            cancelDirectory.isValid() && !cancelPage.isEmpty() &&
            writeZip(cancelZip, {{"page1.png", cancelPage}, {"page2.png", cancelPage}}) &&
            write7Zip(cancel7z, {{"page1.png", cancelPage}, {"page2.png", cancelPage}});
        const QStringList extensions{QStringLiteral("png")};
        // Listed before cancelling, so the indexed libzip read can be tried.
        const auto indexedListing = ketupaview::archive::listImages(cancelZip, extensions);
        const ketupaview::CancellationFlag cancelled = ketupaview::makeCancellationFlag();
        cancelled->store(true);
        const ketupaview::CancellationScope scope(cancelled);
        const auto zipListing = ketupaview::archive::listImages(cancelZip, extensions);
        const auto sevenZipListing = ketupaview::archive::listImages(cancel7z, extensions);
        const auto zipRead =
            ketupaview::archive::readImageEntry(cancelZip, QStringLiteral("page2.png"));
        const auto sevenZipRead =
            ketupaview::archive::readImageEntry(cancel7z, QStringLiteral("page2.png"));
        ok &= check(wroteCancelFixtures && zipListing.images.empty() &&
                        !zipListing.error.isEmpty() && sevenZipListing.images.empty() &&
                        !sevenZipListing.error.isEmpty(),
                    "cancelled ZIP and 7z listings stop without results");
        ketupaview::archive::ReadResult indexedRead;
        if (indexedListing.images.size() == 2) {
            const auto &entry = indexedListing.images.back();
            indexedRead = ketupaview::archive::readImageEntry(
                cancelZip, entry.path,
                {entry.zipCentralDirectoryIndex, indexedListing.archiveSizeBytes,
                 indexedListing.archiveModifiedTimeMs, entry.uncompressedSize,
                 entry.modifiedTimeSeconds, entry.zipCrc32});
        }
        ok &= check(indexedListing.images.size() == 2 && indexedRead.bytes.isEmpty() &&
                        !indexedRead.error.isEmpty(),
                    "a cancelled indexed ZIP member read stops without data");
        ok &= check(zipRead.bytes.isEmpty() && !zipRead.error.isEmpty() &&
                        sevenZipRead.bytes.isEmpty() && !sevenZipRead.error.isEmpty(),
                    "cancelled ZIP and 7z member reads stop without data");
    }

    {
        QTemporaryDir videoDirectory;
        ok &= videoDirectory.isValid() && largeArchiveVideosAreExtracted(videoDirectory.path());
    }
    return ok ? 0 : 2;
}
