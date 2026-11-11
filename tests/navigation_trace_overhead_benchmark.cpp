#include "image/image_loading_controller.h"
#include "performance/navigation_trace_session.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QThread>

#include <iostream>
#include <memory>

namespace {

qint64 runBatch(const QString &fixturePath, bool recording, QString *logPath, int iterations)
{
    ketupaview::ui::ImageLoadingFileOperations operations;
    auto revisionCall = std::make_shared<int>(0);
    operations.getRevision = [revisionCall](const QString &, ketupaview::CollectionKind, const QStringList &) {
        const int revision = (*revisionCall)++ / 2;
        return ketupaview::ui::CollectionRevision{64 + revision, 1000 + revision, true};
    };
    operations.decode = [](const ketupaview::ImageReference &, bool, std::int64_t) {
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(64, 48, QImage::Format_ARGB32);
        result.image.fill(Qt::blue);
        return result;
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, std::move(operations));
    QElapsedTimer total;
    total.start();
    for (int index = 0; index < iterations; ++index) {
        const auto operationId = recording
            ? ketupaview::ui::NavigationTraceSession::beginCommand(
                  QStringLiteral("next_page"), QStringLiteral("programmatic"))
            : ketupaview::ui::NavigationOperationId{0};
        bool ready = false;
        loader.requestImage(
            {ketupaview::ui::toUtf8Path(fixturePath),
             ketupaview::ui::toUtf8Path(QStringLiteral("generated-page.png"))},
            false, false,
            [&ready, operationId](const ketupaview::ImageReference &,
                                  ketupaview::ui::ImageDecodeResult result, bool, bool current) {
                ready = current && !result.image.isNull();
                if (operationId != 0) {
                    ketupaview::ui::NavigationPerformance::instant(
                        operationId, ketupaview::ui::NavigationPerfStage::CanvasImageSet,
                        result.image.sizeInBytes(), true);
                    ketupaview::ui::NavigationPerformance::instant(
                        operationId, ketupaview::ui::NavigationPerfStage::FirstPaint);
                }
            }, operationId);
        QElapsedTimer one;
        one.start();
        while (!ready && one.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(1);
        }
        if (!ready || !loader.waitForPendingLoads(5000)) {
            return -1;
        }
    }
    if (recording && logPath != nullptr) {
        // Session is scoped by the caller; its writer drains on destruction.
        Q_UNUSED(logPath)
    }
    return total.nsecsElapsed();
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    const QString fixturePath = temporary.filePath(QStringLiteral("generated-fixture.zip"));
    QFile fixture(fixturePath);
    if (!fixture.open(QIODevice::WriteOnly) ||
        fixture.write("generated-local-fixture") < 0) {
        return 2;
    }
    fixture.close();

    constexpr int iterations = 40;
    const qint64 disabledNs = runBatch(fixturePath, false, nullptr, iterations);
    if (disabledNs < 0) {
        std::cerr << "disabled synthetic batch failed\n";
        return 1;
    }
    const QString tracePath = temporary.filePath(QStringLiteral("overhead.jsonl"));
    qint64 enabledNs = -1;
    {
        ketupaview::ui::NavigationTraceSession session(
            tracePath, QStringLiteral("synthetic_overhead"));
        if (!session.isActive()) {
            std::cerr << "could not initialize selected temporary trace output\n";
            return 1;
        }
        enabledNs = runBatch(fixturePath, true, nullptr, iterations);
    }
    if (enabledNs < 0) {
        std::cerr << "recorded synthetic batch failed\n";
        return 1;
    }
    const double disabledUs = disabledNs / 1000.0 / iterations;
    const double enabledUs = enabledNs / 1000.0 / iterations;
    const double overheadPercent = disabledUs > 0
                                       ? (enabledUs - disabledUs) * 100.0 / disabledUs
                                       : 0.0;
    std::cout << "mode,n,total_ms,mean_ms_per_operation\n"
              << "logging_disabled," << iterations << ',' << disabledNs / 1.0e6 << ','
              << disabledUs / 1000.0 << '\n'
              << "jsonl_recording," << iterations << ',' << enabledNs / 1.0e6 << ','
              << enabledUs / 1000.0 << '\n'
              << "recording_overhead_percent," << iterations << ',' << overheadPercent << ','
              << (enabledUs - disabledUs) / 1000.0 << '\n'
              << "measurement_note,synthetic fake decoder and GUI callback; no native presentation"
              << '\n';
    return 0;
}
