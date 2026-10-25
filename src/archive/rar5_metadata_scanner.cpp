#include "rar5_metadata_scanner.h"

#include <ketupaview/archive/archive_backend.h>

#include <QByteArray>
#include <QFile>

#include <array>
#include <cstdint>
#include <limits>
#include <optional>

namespace ketupaview::archive::detail {
namespace {

constexpr std::array<char, 8> Rar5Signature{
    'R', 'a', 'r', '!', '\x1a', '\x07', '\x01', '\x00'};
constexpr qint64 MaximumSfxPrefixBytes = 1024 * 1024;
constexpr qsizetype MaximumHeaderBytes = 2 * 1024 * 1024;
constexpr std::size_t MaximumHeaderBlocks = MaxArchiveEntries + 128;

struct VariableInteger final {
    std::uint64_t value = 0;
    QByteArray encoded;
};

std::optional<std::uint64_t> readVint(const QByteArray &bytes, qsizetype &offset)
{
    std::uint64_t result = 0;
    unsigned shift = 0;
    for (int count = 0; count < 10 && offset < bytes.size(); ++count) {
        const auto byte = static_cast<unsigned char>(bytes.at(offset++));
        if (shift >= 64 || ((byte & 0x7fU) != 0 && shift > 57)) {
            return std::nullopt;
        }
        result |= static_cast<std::uint64_t>(byte & 0x7fU) << shift;
        if ((byte & 0x80U) == 0) {
            return result;
        }
        shift += 7;
    }
    return std::nullopt;
}

std::optional<VariableInteger> readHeaderSize(QFile &file)
{
    VariableInteger result;
    std::uint64_t value = 0;
    for (int count = 0; count < 3; ++count) {
        const QByteArray byte = file.read(1);
        if (byte.size() != 1) {
            return std::nullopt;
        }
        result.encoded.append(byte);
        const auto data = static_cast<unsigned char>(byte.at(0));
        value |= static_cast<std::uint64_t>(data & 0x7fU) << (7U * count);
        if ((data & 0x80U) == 0) {
            result.value = value;
            return result;
        }
    }
    return std::nullopt;
}

std::optional<QByteArray> readExact(QFile &file, qsizetype size)
{
    if (size < 0 || size > MaximumHeaderBytes) {
        return std::nullopt;
    }
    QByteArray bytes(size, Qt::Uninitialized);
    qsizetype done = 0;
    while (done < size) {
        const qint64 count = file.read(bytes.data() + done, size - done);
        if (count <= 0) {
            return std::nullopt;
        }
        done += static_cast<qsizetype>(count);
    }
    return bytes;
}

std::uint32_t rar5Crc32(const QByteArray &first, const QByteArray &second)
{
    std::uint32_t crc = 0xffffffffU;
    const auto update = [&crc](unsigned char byte) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xedb88320U & mask);
        }
    };
    for (const char byte : first) {
        update(static_cast<unsigned char>(byte));
    }
    for (const char byte : second) {
        update(static_cast<unsigned char>(byte));
    }
    return ~crc;
}

std::uint32_t littleEndian32(const QByteArray &bytes)
{
    return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(0))) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(1))) << 8U) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(2))) << 16U) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(3))) << 24U);
}

Rar5MetadataStatus scanFileExtraRecords(const QByteArray &header,
                                        qsizetype &offset,
                                        std::uint64_t extraSize)
{
    if (extraSize > static_cast<std::uint64_t>(header.size() - offset)) {
        return Rar5MetadataStatus::Invalid;
    }
    const qsizetype extraEnd = header.size();
    if (static_cast<std::uint64_t>(extraEnd - offset) != extraSize) {
        return Rar5MetadataStatus::Invalid;
    }
    while (offset < extraEnd) {
        const auto recordSize = readVint(header, offset);
        if (!recordSize || *recordSize == 0 ||
            *recordSize > static_cast<std::uint64_t>(extraEnd - offset)) {
            return Rar5MetadataStatus::Invalid;
        }
        const qsizetype recordEnd = offset + static_cast<qsizetype>(*recordSize);
        const auto recordType = readVint(header, offset);
        if (!recordType || offset > recordEnd) {
            return Rar5MetadataStatus::Invalid;
        }
        if (*recordType == 0x01) { // File encryption record.
            return Rar5MetadataStatus::Encrypted;
        }
        offset = recordEnd;
    }
    return offset == extraEnd ? Rar5MetadataStatus::Clear
                              : Rar5MetadataStatus::Invalid;
}

Rar5MetadataStatus inspectHeader(const QByteArray &header)
{
    qsizetype offset = 0;
    const auto blockType = readVint(header, offset);
    const auto blockFlags = readVint(header, offset);
    if (!blockType || !blockFlags) {
        return Rar5MetadataStatus::Invalid;
    }
    if ((*blockFlags & 0x18U) != 0) { // Split before/after: multi-volume archive.
        return Rar5MetadataStatus::MultiVolume;
    }
    std::uint64_t extraSize = 0;
    if ((*blockFlags & 0x01U) != 0) {
        const auto value = readVint(header, offset);
        if (!value) {
            return Rar5MetadataStatus::Invalid;
        }
        extraSize = *value;
    }
    if ((*blockFlags & 0x02U) != 0) {
        if (!readVint(header, offset)) {
            return Rar5MetadataStatus::Invalid;
        }
    }

    if (*blockType == 0x04) { // Archive encryption header.
        return Rar5MetadataStatus::Encrypted;
    }
    if (*blockType != 0x02 && *blockType != 0x03) {
        return Rar5MetadataStatus::Clear;
    }

    const auto fileFlags = readVint(header, offset);
    if (!fileFlags || !readVint(header, offset) || !readVint(header, offset)) {
        return Rar5MetadataStatus::Invalid;
    }
    if ((*fileFlags & 0x02U) != 0 && header.size() - offset >= 4) {
        offset += 4;
    } else if ((*fileFlags & 0x02U) != 0) {
        return Rar5MetadataStatus::Invalid;
    }
    if ((*fileFlags & 0x04U) != 0 && header.size() - offset >= 4) {
        offset += 4;
    } else if ((*fileFlags & 0x04U) != 0) {
        return Rar5MetadataStatus::Invalid;
    }
    if (!readVint(header, offset) || !readVint(header, offset)) {
        return Rar5MetadataStatus::Invalid;
    }
    const auto nameSize = readVint(header, offset);
    if (!nameSize || *nameSize > static_cast<std::uint64_t>(header.size() - offset)) {
        return Rar5MetadataStatus::Invalid;
    }
    offset += static_cast<qsizetype>(*nameSize);

    if ((*blockFlags & 0x01U) == 0) {
        return offset == header.size() ? Rar5MetadataStatus::Clear
                                       : Rar5MetadataStatus::Invalid;
    }
    return scanFileExtraRecords(header, offset, extraSize);
}

} // namespace

Rar5MetadataStatus scanRar5Metadata(const QString &archivePath)
{
    QFile file(archivePath);
    if (!file.open(QIODevice::ReadOnly)) {
        // Let libarchive report its native path/open error. On Windows this
        // retains archive_read_open_filename_w() as the authoritative opener.
        return Rar5MetadataStatus::NotRar5;
    }
    const QByteArray signature(Rar5Signature.data(),
                               static_cast<qsizetype>(Rar5Signature.size()));
    const QByteArray initialBytes = file.read(static_cast<qint64>(Rar5Signature.size()));
    qint64 signatureOffset = 0;
    if (initialBytes != signature) {
        static constexpr std::array<char, 7> Rar3Signature{
            'R', 'a', 'r', '!', '\x1a', '\x07', '\x00'};
        if (initialBytes.startsWith(QByteArray(Rar3Signature.data(),
                                               static_cast<qsizetype>(Rar3Signature.size())))) {
            return Rar5MetadataStatus::NotRar5;
        }
        if (!file.seek(0)) {
            return Rar5MetadataStatus::Invalid;
        }
        const QByteArray prefix = file.read(MaximumSfxPrefixBytes +
                                            static_cast<qint64>(Rar5Signature.size()));
        const qsizetype found = prefix.indexOf(signature);
        if (found < 0) {
            return Rar5MetadataStatus::NotRar5;
        }
        signatureOffset = found;
    }
    if (!file.seek(signatureOffset + static_cast<qint64>(Rar5Signature.size()))) {
        return Rar5MetadataStatus::Invalid;
    }

    std::size_t blockCount = 0;
    std::size_t fileEntryCount = 0;
    while (!file.atEnd()) {
        if (++blockCount > MaximumHeaderBlocks) {
            return Rar5MetadataStatus::TooManyEntries;
        }
        const auto crcBytes = readExact(file, 4);
        const auto headerSize = readHeaderSize(file);
        if (!crcBytes || !headerSize || headerSize->value < 3 ||
            headerSize->value > static_cast<std::uint64_t>(MaximumHeaderBytes)) {
            return Rar5MetadataStatus::Invalid;
        }
        const auto header = readExact(file, static_cast<qsizetype>(headerSize->value));
        if (!header || rar5Crc32(headerSize->encoded, *header) != littleEndian32(*crcBytes)) {
            return Rar5MetadataStatus::Invalid;
        }
        qsizetype typeOffset = 0;
        const auto blockType = readVint(*header, typeOffset);
        if (!blockType) {
            return Rar5MetadataStatus::Invalid;
        }
        if (*blockType == 0x02 && ++fileEntryCount > MaxArchiveEntries) {
            return Rar5MetadataStatus::TooManyEntries;
        }
        const Rar5MetadataStatus status = inspectHeader(*header);
        if (status != Rar5MetadataStatus::Clear) {
            return status;
        }

        qsizetype offset = 0;
        const auto parsedBlockType = readVint(*header, offset);
        const auto blockFlags = readVint(*header, offset);
        if (!parsedBlockType || !blockFlags) {
            return Rar5MetadataStatus::Invalid;
        }
        if ((*blockFlags & 0x01U) != 0 && !readVint(*header, offset)) {
            return Rar5MetadataStatus::Invalid;
        }
        std::uint64_t dataSize = 0;
        if ((*blockFlags & 0x02U) != 0) {
            const auto size = readVint(*header, offset);
            if (!size) {
                return Rar5MetadataStatus::Invalid;
            }
            dataSize = *size;
        }
        if (*parsedBlockType == 0x05) {
            return Rar5MetadataStatus::Clear;
        }
        const qint64 currentPosition = file.pos();
        const qint64 fileSize = file.size();
        if (currentPosition < 0 || fileSize < currentPosition ||
            dataSize > static_cast<std::uint64_t>(fileSize - currentPosition) ||
            dataSize > static_cast<std::uint64_t>((std::numeric_limits<qint64>::max)())) {
            return Rar5MetadataStatus::Invalid;
        }
        if (dataSize > 0 && !file.seek(currentPosition + static_cast<qint64>(dataSize))) {
            return Rar5MetadataStatus::Invalid;
        }
    }
    return Rar5MetadataStatus::Invalid;
}

} // namespace ketupaview::archive::detail
