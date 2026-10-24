#pragma once

#include <QByteArray>
#include <QColor>
#include <QString>

#include <vector>

namespace ketupaview::archive_test {

struct ZipItem final {
    QByteArray path;
    QByteArray bytes;
    bool symbolicLink = false;
    bool directory = false;
};

[[nodiscard]] bool writeZip(const QString &path, const std::vector<ZipItem> &items,
                            bool stored = false);
[[nodiscard]] bool write7Zip(const QString &path, const std::vector<ZipItem> &items);
[[nodiscard]] bool writeEncryptedZip(const QString &path, const QByteArray &memberPath,
                                     const QByteArray &memberBytes);
[[nodiscard]] bool corruptStoredMemberPayload(const QString &path,
                                              const QByteArray &memberBytes);
[[nodiscard]] QByteArray pngBytes(const QColor &color);
[[nodiscard]] QByteArray animatedGifBytes();

#ifdef KETUPAVIEW_HAS_WEBP
[[nodiscard]] bool writeWebPFixtures(const QString &directory);
#endif

} // namespace ketupaview::archive_test
