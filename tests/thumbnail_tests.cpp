#include "archive_test_fixtures.h"
#include "smoke/main_window_smoke_tests.h"

#include "image/page_formats.h"
#include "thumbnails/thumbnail_disk_cache.h"
#include "thumbnails/thumbnail_generator.h"
#include "thumbnails/thumbnail_list_model.h"
#include "thumbnails/thumbnail_overview_window.h"

#include <ketupaview/archive/archive_backend.h>

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QColor>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QListView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QThread>

#include <iostream>
#include <memory>
#include <vector>

using ketupaview::ImageReference;
using ketupaview::ui::PageFormats;
using ketupaview::ui::ThumbnailDiskCache;
using ketupaview::ui::ThumbnailGenerator;
using ketupaview::ui::ThumbnailListModel;
using ketupaview::ui::ThumbnailOverviewWindow;
using ketupaview::ui::ThumbnailSourceRevision;

namespace {

void processEventsFor(int milliseconds)
{
    QDeadlineTimer deadline(milliseconds);
    while (!deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    }
}

template <typename Done>
bool waitUntil(Done done, int timeoutMilliseconds)
{
    QDeadlineTimer deadline(timeoutMilliseconds);
    while (!done() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    }
    return done();
}

void click(QWidget *widget, QPoint position)
{
    const QPointF local(position);
    const QPointF global(widget->mapToGlobal(position));
    QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, local, global, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &press);
    QApplication::sendEvent(widget, &release);
}

void pressKey(QWidget *widget, int key)
{
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(widget, &press);
    QApplication::sendEvent(widget, &release);
}

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
    }
    return condition;
}

QByteArray jpegBytes(const QColor &color, QSize size)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    (void)buffer.open(QIODevice::WriteOnly);
    (void)image.save(&buffer, "JPEG", 90);
    return bytes;
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

ImageReference filePage(const QString &path)
{
    ImageReference page;
    page.containerPath = path.toStdString();
    page.fileSizeBytes = QFileInfo(path).size();
    return page;
}

ImageReference archivePage(const QString &archive, const QString &entry)
{
    ImageReference page;
    page.containerPath = archive.toStdString();
    page.entryPath = entry.toStdString();
    return page;
}

ThumbnailDiskCache cacheIn(const QString &directory)
{
    ThumbnailDiskCache cache;
    cache.setDirectory(directory);
    cache.setKey(QByteArray(32, 'k'));
    return cache;
}

PageFormats formatsWithVideo()
{
    PageFormats formats;
    formats.extensions = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("mp4")};
    formats.videoExtensions = {QStringLiteral("mp4")};
    formats.revision = 1;
    return formats;
}

// Requests every page and collects what the generator reports.
QHash<int, QImage> generateAll(ThumbnailGenerator &generator,
                               std::shared_ptr<const std::vector<ImageReference>> pages,
                               const PageFormats &formats, int expected)
{
    QHash<int, QImage> results;
    const quint64 generation = generator.setPages(pages, formats);
    QObject::connect(&generator, &ThumbnailGenerator::thumbnailReady, &generator,
                     [&results, generation](quint64 reported, int index, const QImage &image) {
                         if (reported == generation) {
                             results.insert(index, image);
                         }
                     });
    QList<int> all;
    for (int index = 0; index < static_cast<int>(pages->size()); ++index) {
        all.append(index);
    }
    generator.request(all);
    (void)waitUntil([&results, expected] { return results.size() >= expected; }, 20000);
    processEventsFor(50);
    QObject::disconnect(&generator, &ThumbnailGenerator::thumbnailReady, &generator, nullptr);
    return results;
}

bool closeTo(const QColor &actual, const QColor &expected)
{
    return qAbs(actual.red() - expected.red()) <= 24 &&
           qAbs(actual.green() - expected.green()) <= 24 &&
           qAbs(actual.blue() - expected.blue()) <= 24;
}

bool fitsThumbnail(const QImage &image)
{
    return !image.isNull() && image.width() <= ketupaview::ui::ThumbnailEdgePixels &&
           image.height() <= ketupaview::ui::ThumbnailEdgePixels;
}

bool diskCacheTests(const QString &root)
{
    bool ok = true;
    const QString images = QDir(root).filePath(QStringLiteral("cache-images"));
    const QString cacheDirectory = QDir(root).filePath(QStringLiteral("cache-only"));
    (void)QDir().mkpath(images);
    const QString imagePath = QDir(images).filePath(QStringLiteral("secret-name.jpg"));
    ok &= check(writeFile(imagePath, jpegBytes(Qt::red, {40, 30})), "fixture image written");
    const ImageReference page = filePage(imagePath);
    const ThumbnailDiskCache cache = cacheIn(cacheDirectory);
    const ThumbnailSourceRevision revision = ketupaview::ui::thumbnailSourceRevision(page);
    QImage thumbnail(20, 15, QImage::Format_RGB32);
    thumbnail.fill(Qt::red);

    ok &= check(revision.valid(), "an existing file has a revision");
    ok &= check(cache.read(page, revision).isNull(), "an empty cache misses");
    ok &= check(cache.write(page, revision, thumbnail), "a thumbnail is written");
    ok &= check(cache.read(page, revision).size() == thumbnail.size(),
                "a written thumbnail is read back");
    const QStringList names = QDir(cacheDirectory).entryList(QDir::Files);
    ok &= check(names.size() == 1 && !names.first().contains(QStringLiteral("secret")) &&
                    names.first().endsWith(QStringLiteral(".thumb")),
                "cache file names do not reveal the page name");

    ThumbnailSourceRevision changed = revision;
    changed.modifiedTimeMs += 1000;
    ok &= check(cache.read(page, changed).isNull(), "a changed source revision misses");
    ThumbnailDiskCache otherKey = cache;
    otherKey.setKey(QByteArray(32, 'x'));
    ok &= check(otherKey.read(page, revision).isNull(), "another installation key misses");

    // Pruning removes the thumbnails used longest ago first.
    std::vector<ImageReference> pages;
    for (int index = 0; index < 4; ++index) {
        const QString path =
            QDir(images).filePath(QStringLiteral("prune-%1.jpg").arg(index));
        (void)writeFile(path, jpegBytes(Qt::green, {40, 30}));
        pages.push_back(filePage(path));
        const ThumbnailSourceRevision pageRevision =
            ketupaview::ui::thumbnailSourceRevision(pages.back());
        (void)cache.write(pages.back(), pageRevision, thumbnail);
    }
    // Give the files distinct ages; the first in name order is the oldest.
    const QFileInfoList files = QDir(cacheDirectory).entryInfoList(QDir::Files, QDir::Name);
    const QDateTime base = QDateTime::currentDateTimeUtc().addDays(-10);
    for (int index = 0; index < files.size(); ++index) {
        QFile file(files[index].absoluteFilePath());
        (void)file.open(QIODevice::ReadWrite);
        (void)file.setFileTime(base.addSecs(index * 60), QFileDevice::FileModificationTime);
    }
    const ThumbnailDiskCache::Usage before = cache.usage();
    ok &= check(before.files == 5 && before.bytes > 0, "usage counts every thumbnail");
    const qint64 oneFile = before.bytes / before.files;
    const int pruned = cache.prune(before.bytes - oneFile);
    ok &= check(pruned >= 1 && cache.usage().files == 5 - pruned,
                "prune removes thumbnails until the cache fits its limit");
    ok &= check(!QFileInfo::exists(files.first().absoluteFilePath()),
                "prune removes the thumbnail used longest ago first");

    const QString foreign = QDir(cacheDirectory).filePath(QStringLiteral("notes.txt"));
    ok &= check(writeFile(foreign, "keep"), "a foreign file is written");
    ok &= check(cache.clear() == 5 - pruned && cache.usage().files == 0,
                "clear removes every thumbnail");
    ok &= check(QFileInfo::exists(foreign), "clear keeps files that are not thumbnails");
    return ok;
}

bool folderGeneratorTests(const QString &root)
{
    bool ok = true;
    const QString folder = QDir(root).filePath(QStringLiteral("folder"));
    (void)QDir().mkpath(folder);
    auto pages = std::make_shared<std::vector<ImageReference>>();
    const QString large = QDir(folder).filePath(QStringLiteral("a-large.jpg"));
    const QString small = QDir(folder).filePath(QStringLiteral("b-small.png"));
    const QString video = QDir(folder).filePath(QStringLiteral("c-video.mp4"));
    const QString broken = QDir(folder).filePath(QStringLiteral("d-broken.jpg"));
    ok &= check(writeFile(large, jpegBytes(Qt::blue, {900, 600})) &&
                    writeFile(small, ketupaview::archive_test::pngBytes(Qt::yellow)) &&
                    writeFile(video, "not decoded") && writeFile(broken, "not an image"),
                "folder fixtures written");
    for (const QString &path : {large, small, video, broken}) {
        pages->push_back(filePage(path));
    }
    const QString cacheDirectory = QDir(root).filePath(QStringLiteral("folder-cache"));
    ThumbnailGenerator generator;
    generator.setSettings(cacheIn(cacheDirectory), 64LL * 1024 * 1024,
                          ketupaview::archive::MaxImageEntryBytes);
    const auto results = generateAll(generator, pages, formatsWithVideo(), 3);
    ok &= check(results.size() == 3 && !results.contains(2),
                "every image page is reported and the video page is skipped");
    ok &= check(fitsThumbnail(results.value(0)) && results.value(0).width() == 256 &&
                    qAbs(results.value(0).height() - 171) <= 1,
                "a large image is reduced to fit the thumbnail edge, keeping its aspect");
    ok &= check(results.value(1).size() == QSize(13, 7),
                "a small image keeps its size");
    ok &= check(results.contains(3) && results.value(3).isNull(),
                "an unreadable image is reported as failed");
    ok &= check(cacheIn(cacheDirectory).usage().files == 2,
                "the readable images are stored in the disk cache");

    // The second time the thumbnails come from the disk cache, so nothing
    // new is written.
    const auto again = generateAll(generator, pages, formatsWithVideo(), 3);
    ok &= check(again.size() == 3 && again.value(0).size() == results.value(0).size(),
                "cached thumbnails are reported again");
    ok &= check(cacheIn(cacheDirectory).usage().files == 2,
                "cached thumbnails are not written twice");
    return ok;
}

bool archiveGeneratorTests(const QString &root)
{
    bool ok = true;
    std::vector<ketupaview::archive_test::ZipItem> items;
    const QColor colors[] = {Qt::red, Qt::green, Qt::blue, Qt::cyan, Qt::magenta};
    for (int index = 0; index < 5; ++index) {
        items.push_back({QStringLiteral("pages/page%1.jpg").arg(index + 1).toUtf8(),
                         jpegBytes(colors[index], {600, 800})});
    }
    items.push_back({"pages/page6.mp4", "video"});
    const QString sevenZip = QDir(root).filePath(QStringLiteral("solid.7z"));
    const QString zip = QDir(root).filePath(QStringLiteral("book.cbz"));
    ok &= check(ketupaview::archive_test::write7Zip(sevenZip, items) &&
                    ketupaview::archive_test::writeZip(zip, items),
                "archive fixtures written");

    // One pass reads the wanted members in archive order.
    QStringList visited;
    const QString passError = ketupaview::archive::readImageEntries(
        sevenZip,
        {QStringLiteral("pages/page4.jpg"), QStringLiteral("pages/page2.jpg"),
         QStringLiteral("pages/missing.jpg")},
        ketupaview::archive::MaxImageEntryBytes,
        [&visited](const QString &entry, ketupaview::archive::ReadResult read) {
            QImage image;
            image.loadFromData(read.bytes);
            if (read.error.isEmpty() && !image.isNull()) {
                visited.append(entry);
            }
            return true;
        });
    ok &= check(passError.isEmpty() &&
                    visited == QStringList({QStringLiteral("pages/page2.jpg"),
                                            QStringLiteral("pages/page4.jpg")}),
                "readImageEntries visits the wanted members once, in archive order");
    int stoppedAfter = 0;
    (void)ketupaview::archive::readImageEntries(
        sevenZip, {QStringLiteral("pages/page1.jpg"), QStringLiteral("pages/page2.jpg")},
        ketupaview::archive::MaxImageEntryBytes,
        [&stoppedAfter](const QString &, ketupaview::archive::ReadResult) {
            ++stoppedAfter;
            return false;
        });
    ok &= check(stoppedAfter == 1, "readImageEntries stops when the visitor returns false");

    for (const QString &archive : {sevenZip, zip}) {
        const auto listing = ketupaview::archive::listImages(
            archive, {QStringLiteral("jpg"), QStringLiteral("mp4")});
        auto pages = std::make_shared<std::vector<ImageReference>>();
        for (const auto &entry : listing.images) {
            pages->push_back(archivePage(archive, entry.path));
        }
        ok &= check(listing.error.isEmpty() && pages->size() == 6, "archive pages listed");
        const QString cacheDirectory =
            QDir(root).filePath(QFileInfo(archive).suffix() + QStringLiteral("-cache"));
        ThumbnailGenerator generator;
        generator.setSettings(cacheIn(cacheDirectory), 64LL * 1024 * 1024,
                              ketupaview::archive::MaxImageEntryBytes);
        ok &= check(ThumbnailGenerator::needsArchivePass(pages->front()) ==
                        (archive == sevenZip),
                    "only 7z/RAR members are made in one archive pass");
        const auto results = generateAll(generator, pages, formatsWithVideo(), 5);
        bool allFit = results.size() == 5 && !results.contains(5);
        for (int index = 0; index < 5; ++index) {
            const QImage image = results.value(index);
            allFit = allFit && fitsThumbnail(image) && image.height() == 256 &&
                     closeTo(image.pixelColor(image.width() / 2, 128), colors[index]);
        }
        ok &= check(allFit, archive == sevenZip
                                ? "every 7z page gets its own thumbnail from one pass"
                                : "every CBZ page gets its own thumbnail");
        ok &= check(cacheIn(cacheDirectory).usage().files == 5,
                    "archive thumbnails are stored in the disk cache");
        const auto cached = generateAll(generator, pages, formatsWithVideo(), 5);
        ok &= check(cached.size() == 5 && cacheIn(cacheDirectory).usage().files == 5,
                    "opening the archive again uses the disk cache");
    }
    return ok;
}

bool modelAndWindowTests()
{
    bool ok = true;
    auto pages = std::make_shared<std::vector<ImageReference>>();
    pages->push_back(filePage(QStringLiteral("/missing/one.jpg")));
    pages->push_back(filePage(QStringLiteral("/missing/two.mp4")));
    pages->push_back(filePage(QStringLiteral("/missing/three.jpg")));
    ThumbnailListModel model;
    model.setPages(pages, formatsWithVideo(), 7);
    ok &= check(model.rowCount() == 3 &&
                    model.data(model.index(0), Qt::DisplayRole).toString() ==
                        QStringLiteral("one.jpg"),
                "the model lists the pages by file name");
    ok &= check(model.expect({0, 1, 2}) == QList<int>({0, 2}),
                "video pages are never expected to get a thumbnail");
    QImage image(10, 10, QImage::Format_RGB32);
    image.fill(Qt::red);
    model.thumbnailReady(6, 0, image);
    ok &= check(model.data(model.index(0), ThumbnailListModel::StateRole).toInt() ==
                    static_cast<int>(ThumbnailListModel::State::Waiting),
                "a thumbnail of an older generation is ignored");
    model.thumbnailReady(7, 0, image);
    model.thumbnailReady(7, 2, {});
    ok &= check(model.data(model.index(0), ThumbnailListModel::StateRole).toInt() ==
                        static_cast<int>(ThumbnailListModel::State::Ready) &&
                    model.data(model.index(1), ThumbnailListModel::StateRole).toInt() ==
                        static_cast<int>(ThumbnailListModel::State::Video) &&
                    model.data(model.index(2), ThumbnailListModel::StateRole).toInt() ==
                        static_cast<int>(ThumbnailListModel::State::Failed),
                "thumbnails, videos and failures have their own states");

    ThumbnailOverviewWindow window(&model, nullptr);
    window.setCollectionName(QStringLiteral("book.cbz"));
    ok &= check(window.windowTitle().contains(QStringLiteral("book.cbz")),
                "the window title names the collection");
    QList<int> wanted;
    QList<int> chosen;
    int closed = 0;
    QObject::connect(&window, &ThumbnailOverviewWindow::wantedRowsChanged, &window,
                     [&wanted](const QList<int> &rows) { wanted = rows; });
    QObject::connect(&window, &ThumbnailOverviewWindow::pageChosen, &window,
                     [&chosen](int row) { chosen.append(row); });
    QObject::connect(&window, &ThumbnailOverviewWindow::closed, &window,
                     [&closed] { ++closed; });
    window.show();
    ok &= check(waitUntil([&wanted] { return !wanted.isEmpty(); }, 2000) &&
                    wanted.contains(0) && wanted.contains(2),
                "showing the window reports the rows on screen");
    window.setCurrentPage(2);
    ok &= check(window.view()->currentIndex().row() == 2,
                "the page shown in the main window is selected");
    const QRect second = window.view()->visualRect(model.index(1));
    click(window.view()->viewport(), second.center());
    ok &= check(chosen == QList<int>({1}), "clicking a thumbnail chooses its page");
    pressKey(window.view(), Qt::Key_Return);
    ok &= check(chosen == QList<int>({1, 1}), "Enter chooses the selected page");
    pressKey(&window, Qt::Key_Escape);
    ok &= check(!window.isVisible() && closed == 1, "Esc closes the window");

    // A double click shows the page and closes the window.
    window.show();
    chosen.clear();
    const QPoint third = window.view()->visualRect(model.index(2)).center();
    const QPointF global(window.view()->viewport()->mapToGlobal(third));
    // As the system delivers it: press, release, double click, release.
    click(window.view()->viewport(), third);
    QMouseEvent doubleClick(QEvent::MouseButtonDblClick, QPointF(third), global, Qt::LeftButton,
                            Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window.view()->viewport(), &doubleClick);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(third), global, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(window.view()->viewport(), &release);
    ok &= check(chosen.contains(2) && !window.isVisible() && closed == 2,
                "a double click chooses the page and closes the window");

    // The Thumbnails shortcut closes the window; the list does not take the
    // key for its type-ahead search first.
    window.setCloseShortcuts({QKeySequence(Qt::Key_T)});
    window.show();
    QKeyEvent override(QEvent::ShortcutOverride, Qt::Key_T, Qt::NoModifier, QStringLiteral("t"));
    QApplication::sendEvent(window.view(), &override);
    QAction *closeAction = nullptr;
    for (QAction *action : window.actions()) {
        if (action->shortcuts().contains(QKeySequence(Qt::Key_T))) {
            closeAction = action;
        }
    }
    ok &= check(!override.isAccepted() && closeAction != nullptr,
                "the Thumbnails shortcut reaches the window");
    if (closeAction != nullptr) {
        closeAction->trigger();
    }
    ok &= check(!window.isVisible() && closed == 3, "the Thumbnails shortcut closes the window");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir root;
    if (!root.isValid()) {
        std::cerr << "FAIL: temporary directory\n";
        return 1;
    }
    bool ok = true;
    ok &= diskCacheTests(root.path());
    ok &= folderGeneratorTests(root.path());
    ok &= archiveGeneratorTests(root.path());
    ok &= modelAndWindowTests();
    {
        // End to end in a real main window, with a solid 7z archive.
        std::vector<ketupaview::archive_test::ZipItem> items;
        for (int index = 0; index < 12; ++index) {
            items.push_back({QStringLiteral("page%1.jpg").arg(index + 1, 2, 10, QLatin1Char('0'))
                                 .toUtf8(),
                             jpegBytes(QColor::fromHsv(index * 30, 200, 220), {800, 1200})});
        }
        const QString archive = QDir(root.path()).filePath(QStringLiteral("overview.7z"));
        ok &= check(ketupaview::archive_test::write7Zip(archive, items),
                    "overview archive fixture written");
        MainWindowSmokeTests window(nullptr,
                                    QDir(root.path()).filePath(QStringLiteral("settings.ini")));
        window.show();
        ok &= check(window.thumbnailOverviewSmokeTest(
                        archive, qEnvironmentVariable("KETUPAVIEW_THUMBNAIL_SCREENSHOT")),
                    "the overview of a 7z archive shows thumbnails and a click shows the page");
        ok &= check(QDir(QDir(root.path()).filePath(QStringLiteral("thumbnails")))
                            .entryList({QStringLiteral("*.thumb")}, QDir::Files)
                            .size() == 12,
                    "the overview fills the cache directory beside the settings file");
    }
    if (ok) {
        std::cout << "thumbnail tests passed\n";
    }
    return ok ? 0 : 1;
}
