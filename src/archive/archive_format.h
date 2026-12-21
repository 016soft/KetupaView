#pragma once

#include <QFileInfo>
#include <QLatin1StringView>
#include <QString>
#include <QStringList>

#include <array>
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

struct ArchiveExtension final {
    const char *suffix;
    ArchiveFormat format;
};

// Single source of truth for the archive file extensions KetupaView opens.
// Format detection, the ZIP backend choice and the Open dialog's
// "All supported" filter all derive from this table.
inline constexpr std::array<ArchiveExtension, 5> ArchiveExtensions{{
    {"zip", ArchiveFormat::Zip},
    {"cbz", ArchiveFormat::Cbz},
    {"7z", ArchiveFormat::SevenZip},
    {"rar", ArchiveFormat::Rar},
    {"cbr", ArchiveFormat::Cbr},
}};

[[nodiscard]] inline ArchiveFormat archiveFormatForPath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix();
    for (const ArchiveExtension &extension : ArchiveExtensions) {
        if (suffix.compare(QLatin1StringView(extension.suffix), Qt::CaseInsensitive) == 0) {
            return extension.format;
        }
    }
    return ArchiveFormat::None;
}

[[nodiscard]] constexpr bool isArchiveFormat(ArchiveFormat format) noexcept
{
    return format != ArchiveFormat::None;
}

// ZIP and CBZ share the indexed libzip backend.
[[nodiscard]] constexpr bool isZipFamily(ArchiveFormat format) noexcept
{
    return format == ArchiveFormat::Zip || format == ArchiveFormat::Cbz;
}

// "*.zip", "*.cbz", ... in table order, for file dialog name filters.
[[nodiscard]] inline QStringList archiveNamePatterns()
{
    QStringList patterns;
    for (const ArchiveExtension &extension : ArchiveExtensions) {
        patterns.append(QStringLiteral("*.") + QLatin1StringView(extension.suffix));
    }
    return patterns;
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
