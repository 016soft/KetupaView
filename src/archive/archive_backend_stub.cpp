#include <ketupaview/archive/archive_backend.h>

namespace ketupaview::archive {

bool isAvailable() noexcept
{
    return false;
}

ListingResult listImages(const QString &, const QStringList &)
{
    return {{}, QCoreApplication::translate("ArchiveErrors", "Archive support is unavailable in this build"), false};
}

ReadResult readImageEntry(const QString &, const QString &, std::int64_t, MemberSink *)
{
    return {{}, QCoreApplication::translate("ArchiveErrors", "Archive support is unavailable in this build"), false};
}

QString readImageEntries(const QString &, const QStringList &, std::int64_t, const EntryVisitor &)
{
    return QCoreApplication::translate("ArchiveErrors", "Archive support is unavailable in this build");
}

} // namespace ketupaview::archive
