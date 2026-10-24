#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool runViewer(const QString &executable, const QString &path, bool expectEmpty)
{
    QProcess process;
    process.setProgram(executable);
    QStringList arguments{path, QStringLiteral("--startup-smoke-test")};
    if (expectEmpty) {
        arguments.append(QStringLiteral("--expect-empty"));
    }
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished();
        std::cerr << "FAIL: KetupaView command-line startup timed out\n";
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        std::cerr << "FAIL: KetupaView startup exited with " << process.exitCode() << ": "
                  << process.readAllStandardError().constData() << '\n';
        return false;
    }
    return true;
}

} // namespace

bool runCliProbe(const QString &executable, const QStringList &arguments,
                 const QString &workingDirectory, bool expectEmpty);

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() < 2) {
        return 2;
    }
    const QString executable = app.arguments().at(1);
    QTemporaryDir directory;
    if (!directory.isValid()) {
        return 1;
    }
    const QString imageDirectory = directory.filePath(QStringLiteral("images"));
    const QString emptyDirectory = directory.filePath(QStringLiteral("empty"));
    const QString leadingDashImage = directory.filePath(QStringLiteral("-leading.png"));
    if (!QDir().mkpath(imageDirectory) || !QDir().mkpath(emptyDirectory)) {
        return 1;
    }
    QImage page(17, 11, QImage::Format_ARGB32);
    page.fill(Qt::magenta);
    if (!page.save(QDir(imageDirectory).filePath(QStringLiteral("page10.png"))) ||
        !page.save(QDir(imageDirectory).filePath(QStringLiteral("page2.png"))) ||
        !page.save(leadingDashImage)) {
        return 1;
    }
    const bool imagePassed = runViewer(executable, imageDirectory, false);
    std::cout << (imagePassed ? "PASS" : "FAIL")
              << ": executable command-line directory selects naturally first image\n";
    const bool emptyPassed = runViewer(executable, emptyDirectory, true);
    std::cout << (emptyPassed ? "PASS" : "FAIL")
              << ": executable handles an empty directory without a modal dialog\n";
    const bool firstOnlyPassed = runCliProbe(executable, {emptyDirectory, imageDirectory},
                                              directory.path(), true);
    std::cout << (firstOnlyPassed ? "PASS" : "FAIL")
              << ": multiple command-line paths open only the first source\n";
    const bool leadingDashPassed = runCliProbe(
        executable, {QStringLiteral("--"), QStringLiteral("-leading.png")},
        directory.path(), false);
    std::cout << (leadingDashPassed ? "PASS" : "FAIL")
              << ": -- permits a leading-dash source path\n";
    return imagePassed && emptyPassed && firstOnlyPassed && leadingDashPassed ? 0 : 1;
}

bool runCliProbe(const QString &executable, const QStringList &arguments,
                 const QString &workingDirectory, bool expectEmpty)
{
    QProcess process;
    process.setProgram(executable);
    process.setArguments(arguments);
    process.setWorkingDirectory(workingDirectory);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("KETUPAVIEW_TEST_CLI_PROBE"), QStringLiteral("1"));
    environment.insert(QStringLiteral("KETUPAVIEW_TEST_CLI_EXPECT_EMPTY"),
                        expectEmpty ? QStringLiteral("1") : QStringLiteral("0"));
    process.setProcessEnvironment(environment);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished();
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
