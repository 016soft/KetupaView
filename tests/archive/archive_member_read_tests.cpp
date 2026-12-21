// readArchiveMember: reads an archive member and refuses one whose archive
// changed since it was listed (size or modification time differ).
#include "archive_test_fixtures.h"
#include "image/archive_member_read.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool check(bool condition, const char *message)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << message << '\n';
    return condition;
}

ketupaview::ImageReference listedMember(const QString &archive, const char *entry)
{
    const QFileInfo info(archive);
    ketupaview::ImageReference reference;
    reference.containerPath = archive.toStdString();
    reference.entryPath = entry;
    reference.sourceSizeBytes = info.size();
    reference.sourceModifiedTimeMs = info.lastModified().toMSecsSinceEpoch();
    return reference;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    using ketupaview::ui::readArchiveMember;
    constexpr std::int64_t Unlimited = 64 * 1024 * 1024;
    bool ok = true;
    QTemporaryDir directory;
    const QByteArray page = ketupaview::archive_test::pngBytes(QColor(Qt::red));
    const QString sevenZip = directory.filePath(QStringLiteral("pages.7z"));
    const QString zip = directory.filePath(QStringLiteral("pages.zip"));
    if (!check(directory.isValid() &&
                   ketupaview::archive_test::write7Zip(sevenZip, {{"page.png", page}}) &&
                   ketupaview::archive_test::writeZip(zip, {{"page.png", page}}),
               "fixtures are written")) {
        return 1;
    }

    const ketupaview::ImageReference listed = listedMember(sevenZip, "page.png");
    const auto read = readArchiveMember(listed, Unlimited);
    ok &= check(read.error.isEmpty() && read.bytes == page,
                "a member of an unchanged 7z archive is read");

    ketupaview::ImageReference resized = listed;
    resized.sourceSizeBytes += 1;
    const auto changedSize = readArchiveMember(resized, Unlimited);
    ok &= check(changedSize.bytes.isEmpty() &&
                    changedSize.error == QStringLiteral(
                                             "Archive changed since its images were listed"),
                "a 7z archive whose size changed since listing is refused");

    ketupaview::ImageReference retouched = listed;
    retouched.sourceModifiedTimeMs -= 1000;
    ok &= check(!readArchiveMember(retouched, Unlimited).error.isEmpty(),
                "a 7z archive whose modification time changed since listing is refused");

    ketupaview::ImageReference unknownRevision = listed;
    unknownRevision.sourceSizeBytes = -1;
    unknownRevision.sourceModifiedTimeMs = -1;
    ok &= check(readArchiveMember(unknownRevision, Unlimited).bytes == page,
                "a member without a listing revision is read");

    // ZIP's own reader validates its snapshot; the generic check is skipped.
    ketupaview::ImageReference zipMember = listedMember(zip, "page.png");
    zipMember.sourceSizeBytes += 1;
    ok &= check(readArchiveMember(zipMember, Unlimited).bytes == page,
                "ZIP members skip the generic revision check");

    const auto limited = readArchiveMember(listed, 16);
    ok &= check(limited.sizeLimitExceeded && limited.bytes.isEmpty(),
                "the size limit applies");

    QByteArray streamed;
    ketupaview::archive::MemberSink sink;
    sink.write = [&streamed](const char *data, std::int64_t size) {
        streamed.append(data, static_cast<qsizetype>(size));
        return true;
    };
    sink.restart = [&streamed] {
        streamed.clear();
        return true;
    };
    const auto sunk = readArchiveMember(listed, Unlimited, &sink);
    ok &= check(sunk.error.isEmpty() && streamed == page, "a sink receives the member's bytes");
    return ok ? 0 : 1;
}
