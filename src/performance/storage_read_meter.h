#pragma once

#include <QtGlobal>

namespace ketupaview::ui {

// Measures how long one image decode waits for its storage (a local disk or
// a network share), separately from decompressing and decoding.
//
// A Scope on the decoding thread collects the time and bytes of every read
// that the low-level readers report with add() (the ZIP file source, the
// libarchive file reader and the image file device). When the scope ends it
// records one StorageRead span (amount: bytes) and a StorageReadSource event
// for the current operation. add() outside a scope does nothing, so listing
// an archive, which uses the same readers, is not counted.
class StorageReadMeter final {
public:
    class Scope final {
    public:
        // `archiveMember`: the decode reads an archive member, not a file.
        explicit Scope(bool archiveMember) noexcept;
        ~Scope();
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;

        [[nodiscard]] qint64 nanoseconds() const noexcept { return nanoseconds_; }
        [[nodiscard]] qint64 bytes() const noexcept { return bytes_; }

    private:
        friend class StorageReadMeter;
        Scope *previous_ = nullptr;
        qint64 nanoseconds_ = 0;
        qint64 bytes_ = 0;
        bool archiveMember_ = false;
    };

    // True when a scope on this thread collects reads; callers skip their
    // clock reads otherwise.
    [[nodiscard]] static bool active() noexcept;
    static void add(qint64 nanoseconds, qint64 bytes) noexcept;
};

} // namespace ketupaview::ui
