// Runs the compiled ketupaview executable with isolated settings folders
// (KETUPAVIEW_TEST_SETTINGS_ROOT) and checks its application log:
//
//   ketupaview_logging_integration_tests <ketupaview> <video-file> <has-mpv 0|1>
//
// The log is created beside KetupaView.ini, appended to across runs, honors
// [logging] in the INI (disabled, rotation limits, malformed values), never
// stops startup when it cannot be written, and records why a video could not
// be played when OpenGL is unavailable.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << std::endl;
    return condition;
}

struct Run final {
    bool finished = false;
    int exitCode = -1;
};

// Opens `source` through the startup smoke test, so the run ends by itself.
Run runViewer(const QString &executable, const QString &settingsRoot, const QString &source,
              const QStringList &extraEnvironment = {})
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("KETUPAVIEW_TEST_SETTINGS_ROOT"), settingsRoot);
    for (const QString &assignment : extraEnvironment) {
        const qsizetype separator = assignment.indexOf(QLatin1Char('='));
        environment.insert(assignment.left(separator), assignment.mid(separator + 1));
    }
    process.setProcessEnvironment(environment);
    process.setProgram(executable);
    process.setArguments({source, QStringLiteral("--startup-smoke-test")});
    process.start();
    Run run;
    run.finished = process.waitForStarted(5000) && process.waitForFinished(30000);
    if (!run.finished) {
        process.kill();
        process.waitForFinished();
        return run;
    }
    run.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    return run;
}

QString readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString settingsFolder(const QString &root)
{
    // QSettings' IniFormat/UserScope path under the test root.
    return QDir(root).filePath(QStringLiteral("KetupaView"));
}

void writeIni(const QString &root, const QList<std::pair<QString, QVariant>> &values)
{
    QDir().mkpath(settingsFolder(root));
    QSettings ini(QDir(settingsFolder(root)).filePath(QStringLiteral("KetupaView.ini")),
                  QSettings::IniFormat);
    for (const auto &[key, value] : values) {
        ini.setValue(key, value);
    }
    ini.sync();
}

void writeFile(const QString &path, const QByteArray &content)
{
    QFile file(path);
    (void)file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    file.write(content);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc < 4) {
        std::cerr << "usage: ketupaview_logging_integration_tests <ketupaview> <video> <has-mpv>\n";
        return 2;
    }
    const QString executable = QString::fromLocal8Bit(argv[1]);
    const QString video = QString::fromLocal8Bit(argv[2]);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 1;
    }
    const QString image = temporary.filePath(QStringLiteral("page.png"));
    QImage page(9, 7, QImage::Format_ARGB32);
    page.fill(Qt::cyan);
    if (!page.save(image)) {
        return 1;
    }
    bool ok = true;

    // A fresh settings folder: the log appears beside KetupaView.ini.
    const QString fresh = temporary.filePath(QStringLiteral("fresh"));
    const QString freshLog = QDir(settingsFolder(fresh)).filePath(QStringLiteral("KetupaView.log"));
    Run run = runViewer(executable, fresh, image);
    ok &= check(run.finished && run.exitCode == 0, "the viewer starts with logging enabled");
    const QString firstText = readAll(freshLog);
    ok &= check(firstText.contains(QStringLiteral("==== KetupaView")) &&
                    firstText.contains(QStringLiteral("ketupaview.app: Qt ")) &&
                    firstText.contains(QStringLiteral("ketupaview.app: OS ")),
                "KetupaView.log is created beside KetupaView.ini with a startup header");
    ok &= check(!firstText.contains(image) && !firstText.contains(QStringLiteral("page.png")),
                "the log does not record the opened file's path or name");
    run = runViewer(executable, fresh, image);
    ok &= check(readAll(freshLog).count(QStringLiteral("==== KetupaView")) == 2,
                "a second run appends to the same log instead of replacing it");

    // [logging] enabled=false
    const QString disabled = temporary.filePath(QStringLiteral("disabled"));
    writeIni(disabled, {{QStringLiteral("logging/enabled"), false}});
    run = runViewer(executable, disabled, image);
    ok &= check(run.finished && run.exitCode == 0 &&
                    !QFileInfo::exists(QDir(settingsFolder(disabled)).filePath(QStringLiteral("KetupaView.log"))),
                "logging turned off in the INI writes no log");

    // Rotation at startup with limits from the INI: 1 MiB, 2 backups.
    const QString rotating = temporary.filePath(QStringLiteral("rotating"));
    writeIni(rotating, {{QStringLiteral("logging/maxFileSizeMiB"), 1},
                        {QStringLiteral("logging/backupCount"), 2}});
    const QString base = QDir(settingsFolder(rotating)).filePath(QStringLiteral("KetupaView.log"));
    writeFile(base, QByteArray("ACTIVE-MARKER\n") + QByteArray(1024 * 1024, 'x'));
    writeFile(base + QStringLiteral(".1"), "BACKUP1-MARKER\n");
    writeFile(base + QStringLiteral(".2"), "BACKUP2-MARKER\n");
    run = runViewer(executable, rotating, image);
    ok &= check(run.finished && run.exitCode == 0 &&
                    readAll(base).contains(QStringLiteral("==== KetupaView")) &&
                    QFileInfo(base).size() < 1024 * 1024 &&
                    readAll(base + QStringLiteral(".1")).startsWith(QStringLiteral("ACTIVE-MARKER")) &&
                    readAll(base + QStringLiteral(".2")).startsWith(QStringLiteral("BACKUP1-MARKER")) &&
                    !QFileInfo::exists(base + QStringLiteral(".3")),
                "a full log rotates to .1, .1 moves to .2, and the oldest is deleted");

    // Malformed values fall back to defaults instead of failing startup.
    const QString malformed = temporary.filePath(QStringLiteral("malformed"));
    writeIni(malformed, {{QStringLiteral("logging/enabled"), QStringLiteral("perhaps")},
                         {QStringLiteral("logging/level"), QStringLiteral("loudest")},
                         {QStringLiteral("logging/maxFileSizeMiB"), QStringLiteral("-5")},
                         {QStringLiteral("logging/backupCount"), QStringLiteral("many")}});
    run = runViewer(executable, malformed, image);
    ok &= check(run.finished && run.exitCode == 0 &&
                    readAll(QDir(settingsFolder(malformed)).filePath(QStringLiteral("KetupaView.log")))
                        .contains(QStringLiteral("==== KetupaView")),
                "malformed [logging] values use the defaults");

    // An unwritable log (a folder in its place) does not stop the viewer.
    const QString blocked = temporary.filePath(QStringLiteral("blocked"));
    QDir().mkpath(QDir(settingsFolder(blocked)).filePath(QStringLiteral("KetupaView.log")));
    run = runViewer(executable, blocked, image);
    ok &= check(run.finished && run.exitCode == 0, "the viewer starts when the log cannot be written");

    if (QByteArray(argv[3]) != "1") {
        std::cout << "SKIP: video logging (this build has no mpv player)" << std::endl;
        return ok ? 0 : 1;
    }
    // Video without OpenGL: the reason is logged and the viewer does not hang.
    const QString noOpenGl = temporary.filePath(QStringLiteral("no-opengl"));
    run = runViewer(executable, noOpenGl, video, {QStringLiteral("KETUPAVIEW_TEST_DISABLE_OPENGL=1")});
    const QString videoLog =
        readAll(QDir(settingsFolder(noOpenGl)).filePath(QStringLiteral("KetupaView.log")));
    // Without a system libmpv (Linux CI) the loader failure is the reason.
    const bool explained =
        (videoLog.contains(QStringLiteral("OpenGL is not usable, video playback is disabled")) ||
         videoLog.contains(QStringLiteral("libmpv could not be loaded"))) &&
        videoLog.contains(QStringLiteral("Video error shown to the user:"));
    ok &= check(run.finished && videoLog.contains(QStringLiteral("ketupaview.video: ")) && explained,
                "a video that cannot be played leaves its reason in the log");
    if (!explained) {
        std::cout << videoLog.toStdString() << std::endl;
    }
    return ok ? 0 : 1;
}
