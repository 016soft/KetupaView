#include "libarchive_file_reader.h"

#include <QCoreApplication>
#include <QFile>

#include <archive.h>

#include "../performance/navigation_performance.h"
#include "../performance/storage_read_meter.h"

#include <algorithm>
#include <cerrno>
#include <limits>
#include <string>
#include <utility>

namespace ketupaview::archive::detail {
namespace {

constexpr qsizetype ReadBlockBytes = 64 * 1024;

QString archiveError(struct archive *reader, const QString &fallback)
{
    const char *error = archive_error_string(reader);
    return error == nullptr ? fallback : QString::fromUtf8(error);
}

} // namespace

struct LibarchiveFileReader::State final {
    explicit State(QString path)
        : archivePath(std::move(path))
        , operationId(ketupaview::ui::NavigationPerformance::currentOperation())
        , tracing(ketupaview::ui::NavigationPerformance::enabled())
    {
    }

    ~State()
    {
#if defined(Q_OS_LINUX)
        if (!tracing) {
            return;
        }
        ketupaview::ui::NavigationPerformance::duration(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileRead,
            readWaitNs, readCount, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileReadBytes,
            readBytes, true);
        ketupaview::ui::NavigationPerformance::duration(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileSeek,
            seekWaitNs, seekCount, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileSkip,
            skipCount, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileReadMaxWait,
            maxReadWaitNs, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileSeekMaxWait,
            maxSeekWaitNs, true);
#endif
    }

#if !defined(Q_OS_WIN)
    static int openCallback(struct archive *reader, void *clientData)
    {
        auto &state = *static_cast<State *>(clientData);
        if (state.file.open(QIODevice::ReadOnly)) {
            return ARCHIVE_OK;
        }
        const QByteArray error = state.file.errorString().toUtf8();
        archive_set_error(reader, EIO, "%s", error.constData());
        return ARCHIVE_FATAL;
    }

    static la_ssize_t readCallback(struct archive *reader, void *clientData,
                                   const void **buffer)
    {
        auto &state = *static_cast<State *>(clientData);
        const bool measure = ketupaview::ui::StorageReadMeter::active();
        const qint64 started = state.tracing || measure
                                   ? ketupaview::ui::NavigationPerformance::nowNs()
                                   : 0;
        state.buffer = state.file.read(ReadBlockBytes);
        if (measure) {
            ketupaview::ui::StorageReadMeter::add(
                ketupaview::ui::NavigationPerformance::nowNs() - started, state.buffer.size());
        }
        if (state.tracing) {
            const qint64 elapsed = std::max<qint64>(
                0, ketupaview::ui::NavigationPerformance::nowNs() - started);
            ++state.readCount;
            state.readBytes += state.buffer.size();
            state.readWaitNs += elapsed;
            state.maxReadWaitNs = std::max(state.maxReadWaitNs, elapsed);
        }
        if (state.buffer.isEmpty() && state.file.error() != QFileDevice::NoError) {
            const QByteArray error = state.file.errorString().toUtf8();
            archive_set_error(reader, EIO, "%s", error.constData());
            return -1;
        }
        *buffer = state.buffer.constData();
        return static_cast<la_ssize_t>(state.buffer.size());
    }

    static la_int64_t skipCallback(struct archive *, void *clientData, la_int64_t request)
    {
        auto &state = *static_cast<State *>(clientData);
        if (state.tracing) {
            ++state.skipCount;
        }
        if (request <= 0) {
            return 0;
        }
        const qint64 oldPosition = state.file.pos();
        const qint64 available = std::max<qint64>(0, state.file.size() - oldPosition);
        const qint64 amount = request > available ? available : static_cast<qint64>(request);
        const qint64 newPosition = oldPosition + amount;
        const qint64 started = state.tracing
                                   ? ketupaview::ui::NavigationPerformance::nowNs()
                                   : 0;
        if (!state.file.seek(newPosition)) {
            state.noteSeek(started);
            return 0;
        }
        state.noteSeek(started);
        return static_cast<la_int64_t>(newPosition - oldPosition);
    }

    static la_int64_t seekCallback(struct archive *reader, void *clientData,
                                   la_int64_t offset, int whence)
    {
        auto &state = *static_cast<State *>(clientData);
        const qint64 started = state.tracing
                                   ? ketupaview::ui::NavigationPerformance::nowNs()
                                   : 0;
        qint64 base = 0;
        switch (whence) {
        case SEEK_SET: base = 0; break;
        case SEEK_CUR: base = state.file.pos(); break;
        case SEEK_END: base = state.file.size(); break;
        default:
            archive_set_error(reader, EINVAL, "%s", "Invalid archive seek origin");
            state.noteSeek(started);
            return ARCHIVE_FATAL;
        }

        if ((offset > 0 && base > (std::numeric_limits<qint64>::max)() - offset) ||
            (offset < 0 && offset < -base)) {
            archive_set_error(reader, EINVAL, "%s", "Archive seek is out of range");
            state.noteSeek(started);
            return ARCHIVE_FATAL;
        }
        const qint64 target = base + offset;
        if (target < 0 || target > state.file.size() || !state.file.seek(target)) {
            archive_set_error(reader, EINVAL, "%s", "Archive seek is out of range");
            state.noteSeek(started);
            return ARCHIVE_FATAL;
        }
        state.noteSeek(started);
        return static_cast<la_int64_t>(state.file.pos());
    }

    static int closeCallback(struct archive *, void *clientData)
    {
        static_cast<State *>(clientData)->file.close();
        return ARCHIVE_OK;
    }

    void noteSeek(qint64 started)
    {
        if (!tracing) {
            return;
        }
        const qint64 elapsed = std::max<qint64>(
            0, ketupaview::ui::NavigationPerformance::nowNs() - started);
        ++seekCount;
        seekWaitNs += elapsed;
        maxSeekWaitNs = std::max(maxSeekWaitNs, elapsed);
    }
#endif

    QString archivePath;
    QFile file;
    QByteArray buffer;
    ketupaview::ui::NavigationOperationId operationId = 0;
    bool tracing = false;
    qint64 readCount = 0;
    qint64 readBytes = 0;
    qint64 readWaitNs = 0;
    qint64 maxReadWaitNs = 0;
    qint64 seekCount = 0;
    qint64 seekWaitNs = 0;
    qint64 maxSeekWaitNs = 0;
    qint64 skipCount = 0;
};

LibarchiveFileReader::LibarchiveFileReader(QString archivePath)
    : state_(std::make_unique<State>(std::move(archivePath)))
{
}

LibarchiveFileReader::~LibarchiveFileReader() = default;

bool LibarchiveFileReader::open(struct archive *reader, QString *error)
{
    // Register only the containers KetupaView browses. Deliberately register
    // no stream filters: 7z, RAR and ZIP decompress their members themselves,
    // and filter_all would let untrusted bytes select external decompressor
    // programs (lrzip, grzip, lzop, ...) or unrelated parsers such as mtree.
    // ZIP stays registered for libzip's unsupported-method fallback and for
    // .cbr files that are really ZIP archives.
    if (archive_read_support_format_7zip(reader) != ARCHIVE_OK ||
        archive_read_support_format_rar(reader) != ARCHIVE_OK ||
        archive_read_support_format_rar5(reader) != ARCHIVE_OK ||
        archive_read_support_format_zip(reader) != ARCHIVE_OK) {
        *error = archiveError(
            reader, QCoreApplication::translate("ArchiveErrors", "Cannot initialize archive reader"));
        return false;
    }
#if defined(Q_OS_WIN)
    // Preserve native wide-path and UNC handling in the Windows backend.
    const std::wstring widePath = state_->archivePath.toStdWString();
    if (archive_read_open_filename_w(reader, widePath.c_str(),
                                     static_cast<std::size_t>(ReadBlockBytes)) != ARCHIVE_OK) {
        *error = archiveError(
            reader, QCoreApplication::translate("ArchiveErrors", "Cannot open archive"));
        return false;
    }
#else
    state_->file.setFileName(state_->archivePath);
    if (archive_read_set_seek_callback(reader, State::seekCallback) < ARCHIVE_WARN) {
        *error = archiveError(
            reader, QCoreApplication::translate("ArchiveErrors", "Cannot initialize archive seek callback"));
        return false;
    }
    if (archive_read_open2(reader, state_.get(), State::openCallback, State::readCallback,
                           State::skipCallback, State::closeCallback) != ARCHIVE_OK) {
        *error = archiveError(
            reader, QCoreApplication::translate("ArchiveErrors", "Cannot open archive"));
        return false;
    }
#endif
    return true;
}

} // namespace ketupaview::archive::detail
