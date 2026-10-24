#pragma once

#include <QFileInfo>
#include <QString>

#include <cstdint>

namespace ketupaview::archive {

enum class ArchiveFormat {
    None,
    Zip,
    Cbz,
    SevenZip,
    Rar,
    Cbr,
};

[[nodiscard]] inline ArchiveFormat archiveFormatForPath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix();
    if (suffix.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0) {
        return ArchiveFormat::Zip;
    }
    if (suffix.compare(QStringLiteral("cbz"), Qt::CaseInsensitive) == 0) {
        return ArchiveFormat::Cbz;
    }
    if (suffix.compare(QStringLiteral("7z"), Qt::CaseInsensitive) == 0) {
        return ArchiveFormat::SevenZip;
    }
    if (suffix.compare(QStringLiteral("rar"), Qt::CaseInsensitive) == 0) {
        return ArchiveFormat::Rar;
    }
    if (suffix.compare(QStringLiteral("cbr"), Qt::CaseInsensitive) == 0) {
        return ArchiveFormat::Cbr;
    }
    return ArchiveFormat::None;
}

[[nodiscard]] constexpr bool isArchiveFormat(ArchiveFormat format) noexcept
{
    return format != ArchiveFormat::None;
}

// These numeric values are part of the navigation trace schema. Keep existing
// IDs stable; RAR and CBR use new, distinct IDs.
[[nodiscard]] constexpr std::int64_t collectionFormatTraceCode(ArchiveFormat format) noexcept
{
    switch (format) {
    case ArchiveFormat::Zip: return 1;
    case ArchiveFormat::Cbz: return 2;
    case ArchiveFormat::SevenZip: return 3;
    case ArchiveFormat::Rar: return 6;
    case ArchiveFormat::Cbr: return 7;
    case ArchiveFormat::None: return 5;
    }
    return 5;
}

} // namespace ketupaview::archive
