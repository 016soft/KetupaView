#pragma once

#include <ketupaview/core/image_sequence.h>

#include <QByteArray>
#include <QImage>
#include <QString>

namespace ketupaview::ui {

// The revision of what a thumbnail shows: the size and modification time of
// the image file, or of the outer archive for an archive member. Taken on the
// worker that makes or reads the thumbnail.
struct ThumbnailSourceRevision final {
    qint64 sizeBytes = -1;
    qint64 modifiedTimeMs = -1;

    [[nodiscard]] bool valid() const noexcept { return sizeBytes >= 0 && modifiedTimeMs >= 0; }
};

// Reads the revision of `page`'s file or archive; invalid when it is missing.
[[nodiscard]] ThumbnailSourceRevision thumbnailSourceRevision(const ImageReference &page);

// The thumbnail overview's thumbnails on disk, one small image file each, in
// the "thumbnails" directory beside the settings file. Like the remembered
// positions (CollectionPositionStore), file names are an HMAC-SHA256 under the
// per-installation key, here of the page's location and revision, so the
// directory does not list which files were viewed (the thumbnails themselves
// still show the pages). A changed file or archive gets a new name; its old
// thumbnail is never read again and ages out.
//
// A value type whose every call touches the file system: worker threads
// only. Several KetupaView processes may share the directory: files are
// written atomically, and a file another process removed is simply a miss.
class ThumbnailDiskCache final {
public:
    void setDirectory(QString directory);
    void setKey(QByteArray key);
    [[nodiscard]] const QString &directory() const noexcept { return directory_; }

    // The cached thumbnail of `page` at `revision`; null when there is none.
    // A hit marks the file as recently used.
    [[nodiscard]] QImage read(const ImageReference &page,
                              const ThumbnailSourceRevision &revision) const;
    [[nodiscard]] bool contains(const ImageReference &page,
                                const ThumbnailSourceRevision &revision) const;
    // Stores `thumbnail` (JPEG, or PNG when it has transparency).
    bool write(const ImageReference &page, const ThumbnailSourceRevision &revision,
               const QImage &thumbnail) const;

    struct Usage final {
        qint64 bytes = 0;
        int files = 0;
    };
    [[nodiscard]] Usage usage() const;
    // Removes the thumbnails used longest ago until at most `maximumBytes`
    // remain. Returns how many were removed.
    int prune(qint64 maximumBytes) const;
    // Removes every thumbnail; files not named like a thumbnail are kept.
    // Returns how many were removed.
    int clear() const;

private:
    [[nodiscard]] QString filePath(const ImageReference &page,
                                   const ThumbnailSourceRevision &revision) const;

    QString directory_;
    QByteArray key_;
};

} // namespace ketupaview::ui
