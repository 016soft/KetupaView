#pragma once

#include <QIODevice>

namespace ketupaview::ui {

// Read-only view of another device that reports end of data once the current
// thread's cooperative cancellation is requested (see core/cancellation.h).
// QImageReader cannot be interrupted, but image plugins read their input in
// chunks while decoding: libjpeg, for example, then finishes almost at once,
// filling the rest of the image with grey. Callers must therefore discard
// the result of a cancelled read.
class CancellableReadDevice final : public QIODevice {
public:
    explicit CancellableReadDevice(QIODevice *source);

    [[nodiscard]] bool isSequential() const override;
    [[nodiscard]] qint64 size() const override;
    bool seek(qint64 position) override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *data, qint64 maxSize) override;

private:
    QIODevice *source_ = nullptr;
};

} // namespace ketupaview::ui
