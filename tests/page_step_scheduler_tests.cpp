// Fast page turning: steps in quick succession load only the page the user
// stops on.
#include "navigation/page_step_scheduler.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSet>
#include <QStringList>
#include <QThread>

#include <iostream>

namespace {

using ketupaview::ImageReference;
using ketupaview::ui::PageStepScheduler;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

void pump(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
}

ImageReference page(int index)
{
    return ImageReference{"book.zip", "p" + std::to_string(index)};
}

struct Recorder final {
    QStringList started;
    int stops = 0;
    QSet<QString> ready;

    PageStepScheduler::Callbacks callbacks()
    {
        PageStepScheduler::Callbacks callbacks;
        callbacks.start = [this](const ImageReference &source, quint64) {
            started.append(QString::fromStdString(source.entryPath));
        };
        callbacks.pageDecoded = [this](const ImageReference &source) {
            return ready.contains(QString::fromStdString(source.entryPath));
        };
        callbacks.stopLoading = [this] { ++stops; };
        return callbacks;
    }
};

bool burstLoadsOnlyTheLastPage()
{
    Recorder recorder;
    PageStepScheduler scheduler(recorder.callbacks());
    scheduler.setSettleMilliseconds(80);
    bool ok = true;
    scheduler.request(page(1), 0);
    ok &= check(recorder.started == QStringList{QStringLiteral("p1")},
                "a single step loads at once");
    for (int index = 2; index <= 8; ++index) {
        pump(20);
        scheduler.request(page(index), 0);
    }
    ok &= check(recorder.started.size() == 1 && scheduler.waiting() && recorder.stops == 7,
                "pages turned past quickly are not loaded; each skipped step stops loading");
    pump(200);
    ok &= check(recorder.started == QStringList({QStringLiteral("p1"), QStringLiteral("p8")}) &&
                    !scheduler.waiting(),
                "the page turning stopped on is loaded once the steps pause");
    pump(PageStepScheduler::RapidStepMilliseconds + 20);
    scheduler.request(page(9), 0);
    ok &= check(recorder.started.last() == QStringLiteral("p9"),
                "a step after a pause loads at once");
    return ok;
}

bool readyPagesShowDuringBurst()
{
    Recorder recorder;
    recorder.ready.insert(QStringLiteral("p3"));
    PageStepScheduler scheduler(recorder.callbacks());
    scheduler.setSettleMilliseconds(80);
    scheduler.request(page(1), 0);
    pump(20);
    scheduler.request(page(2), 0);
    pump(20);
    scheduler.request(page(3), 0);
    bool ok = check(recorder.started.last() == QStringLiteral("p3") && !scheduler.waiting(),
                    "a page decoded already is shown at once while turning quickly");
    pump(200);
    ok &= check(!recorder.started.contains(QStringLiteral("p2")),
                "the skipped page before it is never loaded");
    return ok;
}

bool offAndCancel()
{
    bool ok = true;
    {
        Recorder recorder;
        PageStepScheduler scheduler(recorder.callbacks());
        scheduler.setSettleMilliseconds(0);
        for (int index = 1; index <= 4; ++index) {
            scheduler.request(page(index), 0);
        }
        ok &= check(recorder.started.size() == 4 && recorder.stops == 0,
                    "with the option off every step loads");
    }
    {
        Recorder recorder;
        PageStepScheduler scheduler(recorder.callbacks());
        scheduler.setSettleMilliseconds(80);
        scheduler.request(page(1), 0);
        scheduler.request(page(2), 0);
        scheduler.cancel();
        pump(200);
        ok &= check(recorder.started == QStringList{QStringLiteral("p1")},
                    "opening another source drops the waiting step");
    }
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    bool ok = burstLoadsOnlyTheLastPage();
    ok &= readyPagesShowDuringBurst();
    ok &= offAndCancel();
    return ok ? 0 : 1;
}
