#include "image/image_decoder.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QGuiApplication>
#include <QMovie>
#include <QSet>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTransform>

#include <algorithm>

namespace {

void appendLittleEndian16(QByteArray &bytes, quint16 value)
{
    bytes.append(static_cast<char>(value & 0xff));
    bytes.append(static_cast<char>((value >> 8) & 0xff));
}

void appendLittleEndian32(QByteArray &bytes, quint32 value)
{
    for (int shift = 0; shift < 32; shift += 8) {
        bytes.append(static_cast<char>((value >> shift) & 0xff));
    }
}

void appendChunk(QByteArray &bytes, const char id[4], const QByteArray &payload)
{
    bytes.append(id, 4);
    appendLittleEndian32(bytes, static_cast<quint32>(payload.size()));
    bytes.append(payload);
    if ((payload.size() & 1) != 0) {
        bytes.append('\0');
    }
}

QByteArray onePixelCursor()
{
    QByteArray cursor;
    appendLittleEndian16(cursor, 0);
    appendLittleEndian16(cursor, 2);
    appendLittleEndian16(cursor, 1);
    cursor.append(char(1)); // width
    cursor.append(char(1)); // height
    cursor.append(char(0)); // palette entries
    cursor.append(char(0));
    appendLittleEndian16(cursor, 0); // hotspot x
    appendLittleEndian16(cursor, 0); // hotspot y
    appendLittleEndian32(cursor, 48); // DIB data size
    appendLittleEndian32(cursor, 22); // DIB offset

    appendLittleEndian32(cursor, 40); // BITMAPINFOHEADER size
    appendLittleEndian32(cursor, 1);  // width
    appendLittleEndian32(cursor, 2);  // XOR + AND mask height
    appendLittleEndian16(cursor, 1);  // planes
    appendLittleEndian16(cursor, 32); // bits per pixel
    appendLittleEndian32(cursor, 0);  // BI_RGB
    appendLittleEndian32(cursor, 4);  // image bytes
    appendLittleEndian32(cursor, 0);
    appendLittleEndian32(cursor, 0);
    appendLittleEndian32(cursor, 0);
    appendLittleEndian32(cursor, 0);
    cursor.append(char(0)); // one blue BGRA pixel
    cursor.append(char(0));
    cursor.append(char(255));
    cursor.append(char(255));
    cursor.append(QByteArray(4, '\0')); // aligned AND mask
    return cursor;
}

QByteArray twoFrameAni()
{
    QByteArray ani("RIFF", 4);
    appendLittleEndian32(ani, 0); // filled after all chunks are appended
    ani.append("ACON", 4);

    QByteArray header;
    appendLittleEndian32(header, 36);
    appendLittleEndian32(header, 2); // frames
    appendLittleEndian32(header, 2); // animation steps
    appendLittleEndian32(header, 1); // width
    appendLittleEndian32(header, 1); // height
    appendLittleEndian32(header, 32); // bits per pixel
    appendLittleEndian32(header, 1); // planes
    appendLittleEndian32(header, 6); // default frame rate
    appendLittleEndian32(header, 1); // cursor frames
    appendChunk(ani, "anih", header);

    QByteArray frames("fram", 4);
    const QByteArray cursor = onePixelCursor();
    appendChunk(frames, "icon", cursor);
    appendChunk(frames, "icon", cursor);
    appendChunk(ani, "LIST", frames);
    const quint32 riffSize = static_cast<quint32>(ani.size() - 8);
    for (int index = 0; index < 4; ++index) {
        ani[4 + index] = static_cast<char>((riffSize >> (index * 8)) & 0xff);
    }
    return ani;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QStringList pluginRoots{QCoreApplication::applicationDirPath()};
    const QString testPluginRoot = qEnvironmentVariable("KETUPAVIEW_TEST_PLUGIN_ROOT");
    if (!testPluginRoot.isEmpty() && !pluginRoots.contains(testPluginRoot)) {
        pluginRoots.append(testPluginRoot);
    }
    // Flatpak supplies Qt/KDE image plugins through its SDK and /app plugin
    // prefix; replacing libraryPaths() with only executable paths would hide them.
    if (qEnvironmentVariableIsSet("KETUPAVIEW_TEST_USE_RUNTIME_PLUGINS")) {
        for (const QString &qtRoot : QCoreApplication::libraryPaths()) {
            if (!pluginRoots.contains(qtRoot)) {
                pluginRoots.append(qtRoot);
            }
        }
    }
    QCoreApplication::setLibraryPaths(pluginRoots);
    QTextStream output(stdout);

    if (app.arguments().size() == 3 &&
        app.arguments().at(1) == QStringLiteral("--write-jpeg-fixture")) {
        QImage fixture(64, 40, QImage::Format_RGB32);
        fixture.fill(QColor(35, 125, 210));
        return fixture.save(app.arguments().at(2), "jpeg") ? 0 : 20;
    }

    QList<QByteArray> readerFormats = QImageReader::supportedImageFormats();
    std::sort(readerFormats.begin(), readerFormats.end());
    output << "Runtime Qt image reader formats: "
           << QString::fromLatin1(readerFormats.join(", ")) << Qt::endl;

    QList<QByteArray> movieFormats = QMovie::supportedFormats();
    std::sort(movieFormats.begin(), movieFormats.end());
    output << "Runtime Qt animation formats: "
           << QString::fromLatin1(movieFormats.join(", ")) << Qt::endl;

    QSet<QByteArray> readers;
    for (const QByteArray &format : readerFormats) {
        readers.insert(format.toLower());
    }
    if (!readers.contains("png")) {
        output << "FAIL: required PNG reader is unavailable" << Qt::endl;
        return 1;
    }

    const QList<QByteArray> requiredPluginFormats{
        "ani", "arw", "cr2", "cr3", "dng", "ff", "hdr", "iff", "jp2", "kra", "tiff",
        "ora", "pfm", "phm", "psd", "psb", "pdd", "psdt", "pxr", "heic", "heif", "hif", "im1", "im8",
        "im24", "im32", "ras", "sun", "sct", "tim", "tga", "xcf"};
    for (const QByteArray &format : requiredPluginFormats) {
        if (!readers.contains(format)) {
            output << "FAIL: required image plugin format is unavailable: " << format
                   << Qt::endl;
            return 13;
        }
    }

    const QStringList advertisedExtensions = ketupaview::ui::imageFileExtensions();
    const QStringList requiredExtensions{
        "jpe", "jps", "pnm", "picon", "tga", "tiff", "jp2", "ani", "arw", "cr2",
        "cr3", "dcs", "dng", "ff", "xcf", "iff", "ilbm", "lbm", "kra", "ora", "pxr",
        "tim", "pfm", "phm", "psd", "psb", "pdd", "psdt", "hdr", "sct", "im1", "im8",
        "im24", "im32", "ras", "sun", "heic", "heif", "hif"};
    for (const QString &extension : requiredExtensions) {
        if (!advertisedExtensions.contains(extension)) {
            output << "FAIL: image extension is not advertised: " << extension << Qt::endl;
            return 14;
        }
    }
    // Unlike an extension-only test, decode real HEVC content through both
    // Qt's file reader and the application's file/memory image paths.
    const QString heicPath = QCoreApplication::applicationDirPath() +
        QStringLiteral("/rgb.heic");
    QImageReader heicReader(heicPath);
    heicReader.setAutoTransform(true);
    const QImage heicImage = heicReader.read();
    if (heicImage.isNull() || heicImage.width() <= 0 || heicImage.height() <= 0) {
        output << "FAIL: libheif/HEVC could not decode HEIC fixture: "
               << heicReader.errorString() << Qt::endl;
        return 25;
    }
    const auto ketupaHeic = ketupaview::ui::decodeImage(
        {heicPath.toUtf8().toStdString(), {}}, true);
    if (ketupaHeic.image.isNull() || ketupaHeic.image.size() != heicImage.size()) {
        output << "FAIL: KetupaView HEIC file decode failed: " << ketupaHeic.error
               << Qt::endl;
        return 26;
    }
    QFile heicFile(heicPath);
    if (!heicFile.open(QIODevice::ReadOnly)) {
        output << "FAIL: HEIC fixture file is missing" << Qt::endl;
        return 27;
    }
    QByteArray heicBytes = heicFile.readAll();
    QBuffer heicBuffer(&heicBytes);
    if (!heicBuffer.open(QIODevice::ReadOnly)) {
        output << "FAIL: could not open HEIC memory buffer" << Qt::endl;
        return 28;
    }
    QImageReader heicMemoryReader(&heicBuffer);
    heicMemoryReader.setAutoTransform(true);
    const QImage heicMemoryImage = heicMemoryReader.read();
    if (heicMemoryImage.isNull() || heicMemoryImage.size() != heicImage.size()) {
        output << "FAIL: HEIC in-memory decoding failed: "
               << heicMemoryReader.errorString() << Qt::endl;
        return 29;
    }
    output << "DECODED: HEIC/HEVC file and in-memory buffers ("
           << heicImage.width() << "x" << heicImage.height() << ")" << Qt::endl;

    if (!movieFormats.contains("ani") ||
        !ketupaview::ui::mayBeAnimatedSource({"animation.ani", {}})) {
        output << "FAIL: ANI animation is not exposed to the playback path" << Qt::endl;
        return 15;
    }

    QTemporaryDir temporaryDirectory;
    if (!temporaryDirectory.isValid()) {
        output << "FAIL: cannot create temporary fixture directory" << Qt::endl;
        return 2;
    }

    const QString aniPath = temporaryDirectory.filePath(QStringLiteral("animation.ani"));
    const QByteArray aniBytes = twoFrameAni();
    QFile aniFile(aniPath);
    if (!aniFile.open(QIODevice::WriteOnly) || aniFile.write(aniBytes) != aniBytes.size()) {
        output << "FAIL: cannot write ANI fixture" << Qt::endl;
        return 17;
    }
    aniFile.close();
    QImageReader aniReader(aniPath, "ani");
    if (!aniReader.supportsAnimation() || aniReader.read().isNull()) {
        output << "FAIL: generated ANI fixture did not decode: " << aniReader.errorString()
               << Qt::endl;
        return 18;
    }
    QMovie aniMovie(aniPath, "ani");
    const bool aniMovieValid = aniMovie.isValid();
    const int aniFrameCount = aniMovie.frameCount();
    const bool aniAdvanced = aniMovie.jumpToNextFrame();
    if (!aniMovieValid || aniFrameCount != 2 || !aniAdvanced ||
        aniMovie.currentImage().isNull()) {
        output << "FAIL: ANI QMovie playback (valid=" << aniMovieValid
               << ", frames=" << aniFrameCount << ", advanced=" << aniAdvanced
               << ", current image null=" << aniMovie.currentImage().isNull() << ")" << Qt::endl;
        return 19;
    }
    output << "DECODED: ANI animation (2 frames)" << Qt::endl;

    QByteArray farbfeld("farbfeld", 8);
    for (const quint32 word : {quint32(1), quint32(1)}) {
        farbfeld.append(static_cast<char>((word >> 24) & 0xff));
        farbfeld.append(static_cast<char>((word >> 16) & 0xff));
        farbfeld.append(static_cast<char>((word >> 8) & 0xff));
        farbfeld.append(static_cast<char>(word & 0xff));
    }
    farbfeld.append(QByteArray::fromHex("ffff00000000ffff"));
    const QString farbfeldPath = temporaryDirectory.filePath(QStringLiteral("sample.ff"));
    QFile farbfeldFile(farbfeldPath);
    if (!farbfeldFile.open(QIODevice::WriteOnly) ||
        farbfeldFile.write(farbfeld) != farbfeld.size()) {
        output << "FAIL: cannot write Farbfeld fixture" << Qt::endl;
        return 22;
    }
    farbfeldFile.close();
    const auto farbfeldDecoded = ketupaview::ui::decodeImage(
        {farbfeldPath.toUtf8().toStdString(), {}}, true);
    if (farbfeldDecoded.image.size() != QSize(1, 1)) {
        output << "FAIL: Farbfeld plugin could not decode its fixture: "
               << farbfeldDecoded.error << Qt::endl;
        return 23;
    }
    output << "DECODED: Farbfeld 1x1" << Qt::endl;

    const QString deployedStillWebP =
        QCoreApplication::applicationDirPath() + QStringLiteral("/still.webp");
    const auto deployedWebP = ketupaview::ui::decodeImage(
        {deployedStillWebP.toUtf8().toStdString(), {}}, true);
    if (deployedWebP.image.isNull() || deployedWebP.animated) {
        output << "FAIL: repository still-WebP fixture failed: " << deployedWebP.error << Qt::endl;
        return 21;
    }

    // A lossless WebP header can declare 16384x16384 (1 GiB of RGBA) in a few
    // bytes. libwebp bypasses QImageReader's allocation limit, so the decoder
    // must enforce the same budget before allocating any pixels.
    {
        QTemporaryDir oversizedDirectory;
        const QString oversizedPath = oversizedDirectory.filePath(QStringLiteral("huge.webp"));
        // VP8L: signature 0x2f, then 14-bit (width-1), 14-bit (height-1), alpha, version.
        const QByteArray vp8l = QByteArray::fromHex("2fffffff0f") + QByteArray(11, '\0');
        QByteArray webp("RIFF");
        const quint32 riffSize = static_cast<quint32>(4 + 8 + vp8l.size());
        const quint32 chunkSize = static_cast<quint32>(vp8l.size());
        for (int index = 0; index < 4; ++index) {
            webp.append(static_cast<char>((riffSize >> (index * 8)) & 0xff));
        }
        webp.append("WEBPVP8L");
        for (int index = 0; index < 4; ++index) {
            webp.append(static_cast<char>((chunkSize >> (index * 8)) & 0xff));
        }
        webp.append(vp8l);
        QFile oversizedFile(oversizedPath);
        const bool written = oversizedDirectory.isValid() &&
                             oversizedFile.open(QIODevice::WriteOnly) &&
                             oversizedFile.write(webp) == webp.size();
        oversizedFile.close();
        const auto oversized = ketupaview::ui::decodeImage(
            {oversizedPath.toUtf8().toStdString(), {}}, true);
        if (!written || !oversized.image.isNull() ||
            !oversized.error.contains(QStringLiteral("allocation limit"))) {
            output << "FAIL: oversized WebP was not rejected by the allocation limit: "
                   << oversized.error << Qt::endl;
            return 24;
        }
        output << "PASS: oversized WebP is rejected before allocation" << Qt::endl;
    }

    // A local WebP file is read completely into memory for libwebp. A file
    // larger than the image allocation budget must be rejected from its size
    // alone instead of being read first.
    {
        QTemporaryDir largeDirectory;
        const QString largePath = largeDirectory.filePath(QStringLiteral("large.webp"));
        QFile largeFile(largePath);
        const bool written = largeDirectory.isValid() && largeFile.open(QIODevice::WriteOnly) &&
                             largeFile.write(QByteArray(2 * 1024 * 1024, '\0')) ==
                                 2 * 1024 * 1024;
        largeFile.close();
        const int previousLimit = QImageReader::allocationLimit();
        QImageReader::setAllocationLimit(1);
        const auto large = ketupaview::ui::decodeImage({largePath.toUtf8().toStdString(), {}},
                                                       true);
        QImageReader::setAllocationLimit(previousLimit);
        if (!written || !large.image.isNull() ||
            !large.error.contains(QStringLiteral("allocation limit"))) {
            output << "FAIL: a WebP file larger than the allocation limit was read: "
                   << large.error << Qt::endl;
            return 30;
        }
        output << "PASS: a WebP file larger than the allocation limit is rejected unread"
               << Qt::endl;
    }

    QSet<QByteArray> writers;
    for (const QByteArray &format : QImageWriter::supportedImageFormats()) {
        writers.insert(format.toLower());
    }

    struct Candidate final {
        QByteArray format;
        QByteArray extension;
        QByteArray writerFormat;
    };
    const QList<Candidate> candidates{
        {"png", "png", "png"}, {"jpeg", "jpg", "jpeg"}, {"jpeg", "jpe", "jpeg"},
        {"jpeg", "jps", "jpeg"}, {"ppm", "pnm", "ppm"}, {"xpm", "picon", "xpm"},
        {"gif", "gif", "gif"}, {"webp", "webp", "webp"}, {"tga", "tga", "tga"},
        {"tiff", "tiff", "tiff"}, {"jp2", "jp2", "jp2"}};
    QImage fixture(16, 8, QImage::Format_RGB32);
    fixture.fill(QColor(35, 125, 210));
    int decodedCount = 0;

    for (const Candidate &candidate : candidates) {
        const bool readerAvailable = readers.contains(candidate.format) ||
                                     (candidate.format == "jpeg" && readers.contains("jpg"));
        if (!readerAvailable) {
            output << "UNAVAILABLE: " << candidate.format << Qt::endl;
            continue;
        }

        const QString path = temporaryDirectory.filePath(
            QStringLiteral("fixture.%1").arg(QString::fromLatin1(candidate.extension)));
        QSize expectedSize = fixture.size();
        if (candidate.format == "gif") {
            const QByteArray onePixelGif = QByteArray::fromBase64(
                "R0lGODlhAQABAAD/ACwAAAAAAQABAAACADs=");
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(onePixelGif) != onePixelGif.size()) {
                output << "FAIL: cannot write GIF fixture" << Qt::endl;
                return 3;
            }
            expectedSize = QSize(1, 1);
        } else if (candidate.extension == "picon") {
            const QByteArray xpm =
                "/* XPM */\nstatic const char * const image[] = {\n"
                "\"1 1 1 1\",\n\"a c #000000\",\n\"a\"\n};\n";
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(xpm) != xpm.size()) {
                output << "FAIL: cannot write XPM-backed PICON fixture" << Qt::endl;
                return 16;
            }
            expectedSize = QSize(1, 1);
        } else {
            const bool writerAvailable = writers.contains(candidate.format) ||
                                         (candidate.format == "jpeg" && writers.contains("jpg"));
            if (!writerAvailable) {
                output << "READER PRESENT, NOT EXERCISED: " << candidate.format
                       << " (no matching Qt writer for fixture generation)" << Qt::endl;
                if (candidate.format == "png") {
                    return 4;
                }
                continue;
            }
            if (!fixture.save(path, candidate.writerFormat.constData())) {
                output << "FAIL: cannot write " << candidate.format << " fixture" << Qt::endl;
                return 5;
            }
        }

        QImageReader reader(path, candidate.format);
        reader.setAutoTransform(true);
        if (candidate.format == "webp") {
            output << "WEBP animation capability: " << reader.supportsAnimation() << Qt::endl;
        }
        const QImage decoded = reader.read();
        if (decoded.isNull() || decoded.size() != expectedSize) {
            output << "FAIL: " << candidate.format << " decode failed: "
                   << reader.errorString() << Qt::endl;
            return 6;
        }
        const auto appDecoded = ketupaview::ui::decodeImage(
            {path.toUtf8().toStdString(), {}}, true);
        if (appDecoded.image.isNull() || appDecoded.image.size() != expectedSize) {
            output << "FAIL: KetupaView alias dispatch failed for ."
                   << candidate.extension << ": " << appDecoded.error << Qt::endl;
            return 20;
        }
        output << "DECODED: " << candidate.format << " " << decoded.width() << "x"
               << decoded.height() << Qt::endl;
        ++decodedCount;
    }

    if ((readers.contains("jpeg") || readers.contains("jpg")) &&
        (writers.contains("jpeg") || writers.contains("jpg"))) {
        QImage orientationFixture(32, 16, QImage::Format_RGB32);
        for (int y = 0; y < orientationFixture.height(); ++y) {
            for (int x = 0; x < orientationFixture.width(); ++x) {
                const QColor color = x < 16 ? (y < 8 ? Qt::red : Qt::blue)
                                            : (y < 8 ? Qt::green : Qt::yellow);
                orientationFixture.setPixelColor(x, y, color);
            }
        }
        const QString sourcePath = temporaryDirectory.filePath(QStringLiteral("orientation-source.jpg"));
        const QString orientedPath = temporaryDirectory.filePath(QStringLiteral("orientation-6.jpg"));
        if (!orientationFixture.save(sourcePath, "jpeg")) {
            output << "FAIL: cannot write EXIF orientation source JPEG" << Qt::endl;
            return 8;
        }
        QFile sourceFile(sourcePath);
        if (!sourceFile.open(QIODevice::ReadOnly)) {
            output << "FAIL: cannot read EXIF orientation source JPEG" << Qt::endl;
            return 9;
        }
        QByteArray jpeg = sourceFile.readAll();
        const QByteArray exifOrientation6 = QByteArray::fromHex(
            "ffe1002245786966000049492a0008000000010012010300010000000600000000000000");
        if (!jpeg.startsWith(QByteArray::fromHex("ffd8"))) {
            output << "FAIL: generated JPEG has no SOI marker" << Qt::endl;
            return 10;
        }
        jpeg.insert(2, exifOrientation6);
        QFile orientedFile(orientedPath);
        if (!orientedFile.open(QIODevice::WriteOnly) ||
            orientedFile.write(jpeg) != jpeg.size()) {
            output << "FAIL: cannot write EXIF orientation fixture" << Qt::endl;
            return 11;
        }
        orientedFile.close();

        QImageReader rawReader(orientedPath);
        rawReader.setAutoTransform(false);
        const QImage rawImage = rawReader.read();
        QImageReader transformedReader(orientedPath);
        transformedReader.setAutoTransform(true);
        const QImage transformedImage = transformedReader.read();
        const QImage expectedImage = rawImage.transformed(QTransform().rotate(90));
        if (rawImage.size() != QSize(32, 16) || transformedImage.size() != QSize(16, 32) ||
            transformedImage != expectedImage) {
            output << "FAIL: EXIF orientation 6 was not applied correctly; raw="
                   << rawImage.width() << "x" << rawImage.height() << " transformed="
                   << transformedImage.width() << "x" << transformedImage.height()
                   << " reported transformation=" << static_cast<int>(transformedReader.transformation())
                   << Qt::endl;
            return 12;
        }
        output << "DECODED: JPEG EXIF orientation 6 (32x16 -> 16x32)" << Qt::endl;
    }

    if (decodedCount == 0) {
        output << "FAIL: no image fixtures were decoded" << Qt::endl;
        return 7;
    }
    return 0;
}
