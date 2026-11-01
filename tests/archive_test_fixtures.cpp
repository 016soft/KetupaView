#include "archive_test_fixtures.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>

#include <archive.h>
#include <archive_entry.h>
#include <zip.h>

#include <iostream>
#include <string>
#include <vector>

#ifdef KETUPAVIEW_HAS_WEBP
#include <webp/encode.h>
#include <webp/mux.h>
#endif

namespace ketupaview::archive_test {
bool writeZip(const QString &path, const std::vector<ZipItem> &items,
              bool stored)
{
    struct archive *writer = archive_write_new();
    if (writer == nullptr) {
        return false;
    }
    bool success = archive_write_set_format_zip(writer) == ARCHIVE_OK &&
                   archive_write_set_options(writer, "zip:hdrcharset=UTF-8") == ARCHIVE_OK;
    if (success && stored) {
        success = archive_write_set_format_option(writer, "zip", "compression", "store") >=
                  ARCHIVE_WARN;
    }
    const QByteArray nativePath = QFile::encodeName(path);
    if (success) {
        success = archive_write_open_filename(writer, nativePath.constData()) == ARCHIVE_OK;
    }
    for (const ZipItem &item : items) {
        if (!success) {
            break;
        }
        struct archive_entry *entry = archive_entry_new();
        if (entry == nullptr) {
            success = false;
            break;
        }
        archive_entry_set_pathname_utf8(entry, item.path.constData());
        archive_entry_set_filetype(entry, item.symbolicLink ? AE_IFLNK
                                                            : item.directory ? AE_IFDIR : AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, item.symbolicLink || item.directory ? 0 : item.bytes.size());
        if (item.symbolicLink) {
            archive_entry_set_symlink_utf8(entry, item.bytes.constData());
        }
        success = archive_write_header(writer, entry) == ARCHIVE_OK;
        if (!success) {
            std::cerr << "ZIP header write failed for UTF-8 path " << item.path.toHex().constData()
                      << ": " << (archive_error_string(writer) == nullptr
                                      ? "unknown error"
                                      : archive_error_string(writer)) << '\n';
        }
        if (success && !item.symbolicLink && !item.directory) {
            const la_ssize_t written = archive_write_data(writer, item.bytes.constData(),
                                                           static_cast<std::size_t>(item.bytes.size()));
            success = written == item.bytes.size();
        }
        archive_entry_free(entry);
    }
    if (archive_write_close(writer) != ARCHIVE_OK) {
        std::cerr << "ZIP close failed: " << (archive_error_string(writer) == nullptr
                                                   ? "unknown error"
                                                   : archive_error_string(writer)) << '\n';
        success = false;
    }
    if (archive_write_free(writer) != ARCHIVE_OK) {
        success = false;
    }
    return success;
}

bool corruptStoredMemberPayload(const QString &path, const QByteArray &memberBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite)) {
        return false;
    }
    const QByteArray archiveBytes = file.readAll();
    const qsizetype offset = archiveBytes.indexOf(memberBytes);
    if (offset < 0 || memberBytes.isEmpty()) {
        return false;
    }
    const qsizetype corruptOffset = offset + memberBytes.size() / 2;
    const char original = archiveBytes.at(corruptOffset);
    const char corrupted = static_cast<char>(static_cast<unsigned char>(original) ^ 0x01U);
    return file.seek(corruptOffset) && file.write(&corrupted, 1) == 1;
}

bool write7Zip(const QString &path, const std::vector<ZipItem> &items)
{
    struct archive *writer = archive_write_new();
    if (writer == nullptr) {
        return false;
    }
    bool success = archive_write_set_format_7zip(writer) == ARCHIVE_OK;
    const QByteArray nativePath = QFile::encodeName(path);
    if (success) {
        success = archive_write_open_filename(writer, nativePath.constData()) == ARCHIVE_OK;
    }
    for (const ZipItem &item : items) {
        if (!success) {
            break;
        }
        struct archive_entry *entry = archive_entry_new();
        if (entry == nullptr) {
            success = false;
            break;
        }
        archive_entry_set_pathname_utf8(entry, item.path.constData());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, item.bytes.size());
        success = archive_write_header(writer, entry) == ARCHIVE_OK;
        if (success) {
            const la_ssize_t written = archive_write_data(writer, item.bytes.constData(),
                                                           static_cast<std::size_t>(item.bytes.size()));
            success = written == item.bytes.size();
        }
        archive_entry_free(entry);
    }
    if (archive_write_close(writer) != ARCHIVE_OK) {
        success = false;
    }
    if (archive_write_free(writer) != ARCHIVE_OK) {
        success = false;
    }
    return success;
}

bool writeEncryptedZip(const QString &path, const QByteArray &memberPath,
                       const QByteArray &memberBytes, zip_uint16_t encryptionMethod,
                       const QByteArray &password)
{
    const QByteArray nativePath = QFile::encodeName(path);
    int errorCode = 0;
    zip_t *writer = zip_open(nativePath.constData(), ZIP_CREATE | ZIP_TRUNCATE, &errorCode);
    if (writer == nullptr) {
        return false;
    }
    zip_source_t *source = zip_source_buffer(writer, memberBytes.constData(),
                                             static_cast<zip_uint64_t>(memberBytes.size()), 0);
    if (source == nullptr) {
        zip_discard(writer);
        return false;
    }
    const zip_int64_t index = zip_file_add(writer, memberPath.constData(), source,
                                            ZIP_FL_ENC_UTF_8);
    if (index < 0) {
        zip_source_free(source);
        zip_discard(writer);
        return false;
    }
    if (zip_file_set_encryption(writer, static_cast<zip_uint64_t>(index),
                                encryptionMethod, password.constData()) != 0) {
        zip_discard(writer);
        return false;
    }
    if (zip_close(writer) != 0) {
        zip_discard(writer);
        return false;
    }
    return true;
}

QByteArray pngBytes(const QColor &color)
{
    QImage image(13, 7, QImage::Format_ARGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        return {};
    }
    return bytes;
}

QByteArray animatedGifBytes()
{
    return QByteArray::fromHex(
        "474946383961"                  // GIF89a
        "01000100800000"                // 1x1 canvas, two-color global palette
        "ff00000000ff"                  // red and blue
        "21ff0b4e45545343415045322e30"  // loop forever
        "0301000000"
        "21f904000a000000"              // first frame: 100 ms
        "2c000000000100010000"
        "0202440100"                    // LZW data for palette index 0
        "21f904000a000000"              // second frame: 100 ms
        "2c000000000100010000"
        "02024c0100"                    // LZW data for palette index 1
        "3b");
}

#ifdef KETUPAVIEW_HAS_WEBP
bool writeAnimatedWebPFixture(const QString &path)
{
    constexpr int width = 16;
    constexpr int height = 8;
    WebPAnimEncoderOptions encoderOptions;
    if (!WebPAnimEncoderOptionsInit(&encoderOptions)) {
        return false;
    }
    encoderOptions.anim_params.bgcolor = 0;
    encoderOptions.anim_params.loop_count = 0;
    WebPAnimEncoder *encoder = WebPAnimEncoderNew(width, height, &encoderOptions);
    if (encoder == nullptr) {
        return false;
    }

    WebPConfig config;
    if (!WebPConfigInit(&config)) {
        WebPAnimEncoderDelete(encoder);
        return false;
    }
    config.lossless = 1;
    config.quality = 100.0f;

    const auto addFrame = [encoder, &config](const QColor &color, int timestamp) {
        QImage image(width, height, QImage::Format_RGBA8888);
        image.fill(color);
        WebPPicture picture;
        if (!WebPPictureInit(&picture)) {
            return false;
        }
        picture.width = width;
        picture.height = height;
        picture.use_argb = 1;
        const bool imported = WebPPictureImportRGBA(&picture, image.constBits(),
                                                     image.bytesPerLine()) != 0;
        const bool added = imported && WebPAnimEncoderAdd(encoder, &picture, timestamp, &config);
        WebPPictureFree(&picture);
        return added;
    };

    bool success = addFrame(Qt::red, 0) && addFrame(Qt::blue, 250) &&
                   WebPAnimEncoderAdd(encoder, nullptr, 500, nullptr);
    WebPData output;
    WebPDataInit(&output);
    success = success && WebPAnimEncoderAssemble(encoder, &output);
    if (success) {
        QFile file(path);
        success = file.open(QIODevice::WriteOnly) &&
                  file.write(reinterpret_cast<const char *>(output.bytes),
                             static_cast<qint64>(output.size)) ==
                      static_cast<qint64>(output.size);
    }
    WebPDataClear(&output);
    WebPAnimEncoderDelete(encoder);
    return success;
}

bool writeStillWebPFixture(const QString &path)
{
    QImage image(16, 8, QImage::Format_RGBA8888);
    image.fill(Qt::green);
    uint8_t *encoded = nullptr;
    const size_t encodedSize = WebPEncodeLosslessRGBA(
        image.constBits(), image.width(), image.height(), image.bytesPerLine(), &encoded);
    if (encodedSize == 0 || encoded == nullptr) {
        WebPFree(encoded);
        return false;
    }
    QFile file(path);
    const bool written = file.open(QIODevice::WriteOnly) &&
                         file.write(reinterpret_cast<const char *>(encoded),
                                    static_cast<qint64>(encodedSize)) ==
                             static_cast<qint64>(encodedSize);
    WebPFree(encoded);
    return written;
}

bool writeWebPFixtures(const QString &directory)
{
    return QDir().mkpath(directory) &&
           writeAnimatedWebPFixture(QDir(directory).filePath(QStringLiteral("animated.webp"))) &&
           writeStillWebPFixture(QDir(directory).filePath(QStringLiteral("still.webp")));
}
#endif


} // namespace ketupaview::archive_test
