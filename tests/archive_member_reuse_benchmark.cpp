#include <ketupaview/archive/archive_backend.h>
#include "archive/zip_archive_utils.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

qint64 nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               Clock::now().time_since_epoch())
        .count();
}

struct Target final {
    QString path;
    zip_uint64_t index = 0;
    QByteArray expectedSha256;
};

struct MemberSample final {
    zip_uint64_t index = 0;
    QByteArray sha256;
    qint64 bytes = 0;
    qint64 readNs = 0;
    qint64 lookupNs = 0;
    qint64 dataReadNs = 0;
};

struct ReuseRead final {
    QByteArray bytes;
    QString error;
    qint64 lookupNs = 0;
    qint64 dataReadNs = 0;
};

ReuseRead readWithExistingHandle(zip_t *reader, const Target &target)
{
    ReuseRead result;
    const qint64 lookupStarted = nowNs();
    const zip_int64_t count = zip_get_num_entries(reader, ZIP_FL_UNCHANGED);
    if (count < 0 || target.index >= static_cast<zip_uint64_t>(count)) {
        result.error = QStringLiteral("Member index out of range");
        return result;
    }
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_stat_index(reader, target.index, ZIP_FL_UNCHANGED | ZIP_FL_ENC_GUESS,
                       &stat) != 0 || stat.name == nullptr ||
        ketupaview::archive::detail::normalizedZipEntryPath(stat.name) != target.path ||
        (stat.valid & ZIP_STAT_ENCRYPTION_METHOD) == 0 ||
        stat.encryption_method != ZIP_EM_NONE ||
        (stat.valid & ZIP_STAT_COMP_METHOD) == 0 ||
        !zip_compression_method_supported(stat.comp_method, 0)) {
        result.error = QStringLiteral("Member identity or method validation failed");
        return result;
    }
    if ((stat.valid & ZIP_STAT_SIZE) != 0 &&
        stat.size > static_cast<zip_uint64_t>(
                        ketupaview::archive::MaxImageEntryBytes)) {
        result.error = QStringLiteral("Member exceeds application read limit");
        return result;
    }
    zip_uint8_t operatingSystem = ZIP_OPSYS_DEFAULT;
    zip_uint32_t attributes = 0;
    if (zip_file_get_external_attributes(reader, target.index, ZIP_FL_UNCHANGED,
                                         &operatingSystem, &attributes) != 0 ||
        ((operatingSystem == ZIP_OPSYS_UNIX || operatingSystem == ZIP_OPSYS_OS_X) &&
         ((attributes >> 16) & 0170000U) != 0100000U)) {
        result.error = QStringLiteral("Member is not a regular file");
        return result;
    }
    result.lookupNs = nowNs() - lookupStarted;

    const qint64 dataStarted = nowNs();
    std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(
        zip_fopen_index(reader, target.index, ZIP_FL_UNCHANGED), zip_fclose);
    if (!file) {
        result.error = QString::fromUtf8(zip_strerror(reader));
        return result;
    }
#if defined(_WIN32)
    constexpr std::size_t MaxReadBlock = 1024 * 1024;
#else
    constexpr std::size_t MaxReadBlock = 64 * 1024;
#endif
    constexpr std::size_t MinReadBlock = 64 * 1024;
    std::size_t blockSize = MinReadBlock;
    if ((stat.valid & ZIP_STAT_SIZE) != 0 && stat.size > blockSize) {
        blockSize = static_cast<std::size_t>(std::min<zip_uint64_t>(stat.size, MaxReadBlock));
    }
    std::vector<char> block(blockSize);
    for (;;) {
        const zip_int64_t amount = zip_fread(file.get(), block.data(), block.size());
        if (amount == 0) {
            break;
        }
        if (amount < 0 ||
            amount > ketupaview::archive::MaxImageEntryBytes - result.bytes.size() ||
            amount > std::numeric_limits<qsizetype>::max() - result.bytes.size()) {
            result.error = amount < 0 ? QString::fromUtf8(zip_file_strerror(file.get()))
                                      : QStringLiteral("Member exceeds application read limit");
            result.bytes.clear();
            return result;
        }
        result.bytes.append(block.data(), static_cast<qsizetype>(amount));
    }
    zip_file_t *raw = file.release();
    if (zip_fclose(raw) != 0 ||
        ((stat.valid & ZIP_STAT_SIZE) != 0 &&
         static_cast<zip_uint64_t>(result.bytes.size()) != stat.size)) {
        result.error = QStringLiteral("Member integrity/declared-size check failed");
        result.bytes.clear();
        return result;
    }
    result.dataReadNs = nowNs() - dataStarted;
    return result;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const QStringList args = application.arguments();
    if (args.size() < 6 || (args.size() - 3) % 3 != 0) {
        std::cerr << "usage: archive_member_reuse_benchmark "
                     "<libarchive|libzip-fresh|libzip-reuse> <archive> "
                     "<member> <index> <sha256> [... repeated targets]\n";
        return 2;
    }
    const QString mode = args.at(1);
    const QString archivePath = args.at(2);
    if (mode != QStringLiteral("libarchive") && mode != QStringLiteral("libzip-fresh") &&
        mode != QStringLiteral("libzip-reuse")) {
        return 2;
    }
    const QFileInfo archiveInfo(archivePath);
    const QDateTime modified = archiveInfo.lastModified();
    const std::int64_t archiveMtime = modified.isValid()
                                         ? modified.toMSecsSinceEpoch()
                                         : -1;
    std::vector<Target> targets;
    for (int position = 3; position < args.size(); position += 3) {
        bool indexValid = false;
        const qulonglong index = args.at(position + 1).toULongLong(&indexValid);
        const QByteArray digest = args.at(position + 2).toLatin1().toLower();
        if (!indexValid || digest.size() != 64) {
            return 2;
        }
        targets.push_back({args.at(position), static_cast<zip_uint64_t>(index), digest});
    }

    const qint64 sequenceStarted = nowNs();
    qint64 sharedOpenNs = 0;
    std::unique_ptr<zip_t, decltype(&zip_discard)> sharedReader(nullptr, zip_discard);
    if (mode == QStringLiteral("libzip-reuse")) {
        zip_error_t error;
        zip_error_init(&error);
        const qint64 openStarted = nowNs();
        zip_source_t *source = ketupaview::archive::detail::createZipArchiveSource(
            archivePath, archiveInfo.size(), &error);
        if (source != nullptr) {
            sharedReader.reset(zip_open_from_source(source, ZIP_RDONLY, &error));
            if (!sharedReader) {
                zip_source_free(source);
            }
        }
        sharedOpenNs = nowNs() - openStarted;
        if (!sharedReader) {
            zip_error_fini(&error);
            std::cerr << "Cannot open reused ZIP index\n";
            return 1;
        }
        zip_error_fini(&error);
    }

    std::vector<MemberSample> samples;
    samples.reserve(targets.size());
    for (const Target &target : targets) {
        MemberSample sample;
        sample.index = target.index;
        const qint64 readStarted = nowNs();
        if (mode == QStringLiteral("libarchive")) {
            const ketupaview::archive::ReadResult read =
                ketupaview::archive::readImageEntry(archivePath, target.path);
            if (!read.error.isEmpty()) {
                std::cerr << "Legacy member read failed\n";
                return 1;
            }
            sample.bytes = read.bytes.size();
            sample.sha256 = QCryptographicHash::hash(
                                read.bytes, QCryptographicHash::Sha256).toHex();
            sample.readNs = nowNs() - readStarted;
        } else if (mode == QStringLiteral("libzip-fresh")) {
            const ketupaview::archive::ReadResult read =
                ketupaview::archive::readImageEntry(
                    archivePath, target.path,
                    ketupaview::archive::ZipEntryLocator{
                        static_cast<std::int64_t>(target.index), archiveInfo.size(),
                        archiveMtime, -1, -1, -1});
            if (!read.error.isEmpty()) {
                std::cerr << "Fresh indexed member read failed\n";
                return 1;
            }
            sample.bytes = read.bytes.size();
            sample.sha256 = QCryptographicHash::hash(
                                read.bytes, QCryptographicHash::Sha256).toHex();
            sample.readNs = nowNs() - readStarted;
        } else {
            ReuseRead read = readWithExistingHandle(sharedReader.get(), target);
            if (!read.error.isEmpty()) {
                std::cerr << "Reused indexed member read failed\n";
                return 1;
            }
            sample.bytes = read.bytes.size();
            sample.sha256 = QCryptographicHash::hash(
                                read.bytes, QCryptographicHash::Sha256).toHex();
            sample.lookupNs = read.lookupNs;
            sample.dataReadNs = read.dataReadNs;
            sample.readNs = nowNs() - readStarted;
        }
        if (sample.sha256 != target.expectedSha256) {
            std::cerr << "Sequence member content parity failed\n";
            return 1;
        }
        samples.push_back(std::move(sample));
    }
    const qint64 sequenceNs = nowNs() - sequenceStarted;

    std::cout << std::setprecision(9)
              << "{\"ok\":true,\"mode\":\"" << mode.toLatin1().constData()
              << "\",\"shared_index_open_ms\":" << sharedOpenNs / 1'000'000.0
              << ",\"sequence_ms\":" << sequenceNs / 1'000'000.0
              << ",\"member_count\":" << samples.size()
              << ",\"members\":[";
    for (std::size_t index = 0; index < samples.size(); ++index) {
        const MemberSample &sample = samples[index];
        if (index > 0) {
            std::cout << ',';
        }
        std::cout << "{\"index\":" << sample.index
                  << ",\"read_ms\":" << sample.readNs / 1'000'000.0
                  << ",\"lookup_ms\":" << sample.lookupNs / 1'000'000.0
                  << ",\"data_read_ms\":" << sample.dataReadNs / 1'000'000.0
                  << ",\"bytes\":" << sample.bytes << ",\"sha256\":\"";
        for (const unsigned char byte : sample.sha256) {
            if (byte == '"' || byte == '\\') {
                std::cout << '\\';
            }
            std::cout << static_cast<char>(byte);
        }
        std::cout << "\"}";
    }
    std::cout << "]}\n";
    return 0;
}
