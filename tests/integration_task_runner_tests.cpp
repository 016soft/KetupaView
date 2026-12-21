// IntegrationTaskRunner on both platforms: OS integration work runs on a
// pool thread with the caller's isolated options. On Windows this checks
// that the registry redirect (a per-thread scope) is set up on the worker
// thread too, so tests never write the live registry; on Linux every file
// goes to a temporary XDG data home.
#include "platform/os_integration/integration_task_runner.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <iostream>

using namespace ketupaview::platform;

namespace {

bool check(bool condition, const char *message)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << message << '\n';
    return condition;
}

bool enabled(const QVector<IntegrationState> &states, IntegrationFeature feature)
{
    const auto found = std::find_if(states.cbegin(), states.cend(), [feature](const auto &state) {
        return state.feature == feature;
    });
    return found != states.cend() && found->enabled;
}

// Waits for `signal` of `runner`, at most 30 s; returns whether it came.
template <typename Signal>
bool waitFor(IntegrationTaskRunner &runner, Signal signal)
{
    QEventLoop loop;
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    bool arrived = false;
    QObject::connect(&runner, signal, &loop, [&] {
        arrived = true;
        loop.quit();
    });
    loop.exec();
    return arrived;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    Q_INIT_RESOURCE(ketupaview);
    QTemporaryDir temporary;
    const QString executable = temporary.filePath(QStringLiteral("KetupaView Runner Test.exe"));
    if (!temporary.isValid() || !QFile::copy(QCoreApplication::applicationFilePath(), executable)) {
        return 2;
    }
    IntegrationOptions options;
    options.executablePath = executable;
#ifdef Q_OS_WIN
    const QString registryFile = temporary.filePath(QStringLiteral("registry.ini"));
    options.registryTestFile = registryFile;
#else
    options.dataHome = temporary.filePath(QStringLiteral("data"));
    options.forceFilesystemBackend = true;
    options.appImage = true;
#endif
    constexpr IntegrationFeature feature = IntegrationFeature::ImageAndCbzContextMenu;
    bool ok = true;

    IntegrationTaskRunner runner(options);
    ok &= check(runner.apply({{feature, true}}) && runner.isBusy(),
                "an apply starts in the background");
    ok &= check(!runner.inspect() && !runner.apply({{feature, false}}),
                "a second operation is refused while one runs");
    QVector<IntegrationResult> results;
    QVector<IntegrationState> states;
    QObject::connect(&runner, &IntegrationTaskRunner::applied, &application,
                     [&](const auto &applied, const auto &after, const QString &) {
                         results = applied;
                         states = after;
                     });
    ok &= check(waitFor(runner, &IntegrationTaskRunner::applied) && !runner.isBusy(),
                "applied() arrives on the caller's thread");
    ok &= check(results.size() == 1 && results.first().success && enabled(states, feature),
                "the change is applied and the state read again");
#ifdef Q_OS_WIN
    {
        const QSettings registry(registryFile, QSettings::IniFormat);
        const QStringList keys = registry.allKeys();
        ok &= check(std::any_of(keys.cbegin(), keys.cend(), [](const QString &key) {
                        return key.contains(QStringLiteral("SystemFileAssociations/"));
                    }),
                    "the worker thread wrote to the test registry file, not the live registry");
    }
#endif

    // A runner destroyed mid-apply: the work still finishes, and a later
    // read waits for it (operations are serialized across runners).
    {
        IntegrationTaskRunner leaving(options);
        ok &= check(leaving.apply({{feature, false}}), "a second runner starts removing");
    }
    IntegrationTaskRunner reader(options);
    QVector<IntegrationState> afterRemoval;
    QObject::connect(&reader, &IntegrationTaskRunner::inspected, &application,
                     [&](const auto &read) { afterRemoval = read; });
    ok &= check(reader.inspect() && waitFor(reader, &IntegrationTaskRunner::inspected) &&
                    !afterRemoval.isEmpty() && !enabled(afterRemoval, feature),
                "a destroyed runner's apply completes before a new read");
    return ok ? 0 : 1;
}
