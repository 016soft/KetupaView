// Snapshots of the generated Linux key files: the Dolphin service menus, the
// Nemo actions and the AppImage "Open with" desktop entry, for a native or
// AppImage launcher with an awkward path and for the Flatpak. The expected
// text is written out in full, so a change to any generator shows up as a
// line-by-line difference. Translated `Key[lang]=` lines are checked
// separately against the translation catalogs, so a new translation does not
// break the snapshots. Every file goes to a temporary data home.

#include "platform/os_integration/integration_catalog.h"
#include "platform/os_integration/linux_desktop_entries.h"
#include "platform/os_integration/linux_file_manager_actions.h"
#include "platform/os_integration/linux_owned_files.h"
#include "i18n/system_text.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

using namespace ketupaview::platform;
using namespace ketupaview::platform::linux_detail;

namespace {

constexpr auto images = IntegrationFeature::ImageAndCbzContextMenu;
constexpr auto archives = IntegrationFeature::ZipAnd7zContextMenu;
constexpr auto folders = IntegrationFeature::FolderContextMenu;

bool check(bool condition, const QString &message)
{
    QTextStream stream(condition ? stdout : stderr);
    stream << (condition ? "PASS: " : "FAIL: ") << message << Qt::endl;
    return condition;
}

// The escapes of a key-file string value, written independently of the
// production code so the two can be compared.
QString expectedEscape(QString value)
{
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    value.replace(QLatin1Char('\t'), QStringLiteral("\\t"));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return value;
}

bool isTranslatedLine(const QString &line)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9-]+\\[[^\\]]+\\]="));
    return pattern.match(line).hasMatch();
}

// Compares `actual` without its translated lines to `expected`, and checks
// that each translated `key` line is the catalog's text, escaped, right after
// the untranslated line.
bool matchesSnapshot(const QString &name, const QString &actual, QString expected,
                     const QMap<QString, QString> &placeholders,
                     const QStringList &translatedKeys)
{
    // @DIR@ last: other values contain it.
    for (auto it = placeholders.cbegin(); it != placeholders.cend(); ++it) {
        if (it.key() != QStringLiteral("@DIR@")) {
            expected.replace(it.key(), it.value());
        }
    }
    expected.replace(QStringLiteral("@DIR@"), placeholders.value(QStringLiteral("@DIR@")));
    QStringList untranslated;
    QStringList translated;
    for (const QString &line : actual.split(QLatin1Char('\n'))) {
        (isTranslatedLine(line) ? translated : untranslated).append(line);
    }
    bool ok = true;
    const QString stripped = untranslated.join(QLatin1Char('\n'));
    if (stripped != expected) {
        QTextStream(stderr) << "--- expected " << name << "\n" << expected
                            << "--- actual\n" << stripped << "---" << Qt::endl;
        ok = false;
    }
    ok &= check(stripped == expected, name + QStringLiteral(" matches its snapshot"));

    QStringList expectedTranslated;
    for (const QString &key : translatedKeys) {
        const QString sourceLine = key + QLatin1Char('=');
        QString source;
        for (const QString &line : untranslated) {
            if (line.startsWith(sourceLine)) {
                source = line.mid(sourceLine.size());
            }
        }
        const QByteArray sourceText = source.toUtf8();
        for (const auto &translation :
             ketupaview::i18n::translationsOf("OsIntegration", sourceText.constData())) {
            expectedTranslated.append(key + QLatin1Char('[') + translation.language +
                                      QStringLiteral("]=") + expectedEscape(translation.text));
        }
    }
    ok &= check(translated == expectedTranslated && !translated.isEmpty(),
                name + QStringLiteral(" has an escaped line for each translation (%1)")
                           .arg(translated.size()));
    // A translated line follows the untranslated key it belongs to.
    const QStringList lines = actual.split(QLatin1Char('\n'));
    for (qsizetype index = 1; index < lines.size(); ++index) {
        if (isTranslatedLine(lines.at(index))) {
            const QString key = lines.at(index).section(QLatin1Char('['), 0, 0);
            const QString previous = lines.at(index - 1);
            ok &= check(previous.startsWith(key + QLatin1Char('=')) ||
                            previous.startsWith(key + QLatin1Char('[')),
                        name + QStringLiteral(": ") + lines.at(index).left(12) +
                            QStringLiteral(" is grouped with its key"));
        }
    }
    return ok;
}

QString joinedMimes(IntegrationFeature feature, const IntegrationCatalog &catalog)
{
    return groupMimes(feature, catalog).join(QLatin1Char(';')) + QLatin1Char(';');
}

// The ownership header comes from writeOwned, not from the generator.
QString withoutOwnershipHeader(const QByteArray &contents)
{
    return QString::fromUtf8(contents.mid(contents.indexOf('\n') + 1));
}

constexpr auto ServiceMenu = R"([Desktop Entry]
Type=Service
X-KDE-ServiceTypes=KonqPopupMenu/Plugin
MimeType=@MIMES@
Actions=ViewWithKetupaView;

[Desktop Action ViewWithKetupaView]
Name=View with KetupaView
Icon=@ICON@
Exec=@EXEC@
)";

constexpr auto NemoAction = R"([Nemo Action]
Name=View with KetupaView
Exec=@EXEC@
Icon-Name=@ICON@
Selection=notnone
@FILTER@
)";

constexpr auto AppImageEntry = R"([Desktop Entry]
Type=Application
Name=KetupaView
Comment=Image viewer with folder and archive navigation
Exec=@EXEC@
Icon=@ICON@
StartupWMClass=KetupaView
X-KetupaView-Launcher=@LAUNCHER64@
Terminal=false
Categories=Graphics;Viewer;
MimeType=@MIMES@
)";

// The launcher's directory holds every character the Exec quoting handles:
// space, $, %, double and single quotes, backtick and backslash.
constexpr auto AwkwardDirectory = R"(odd $dir/100% "q" `bq` back\slash 'it')";

// The awkward part of the launcher path as each format writes it.
// Desktop Entry: a double-quoted argument (\\ \" \` \$ escaped, % doubled),
// then the key-file escapes (each backslash doubled again).
constexpr auto DesktopExecLauncher =
    R"("@DIR@/odd \\$dir/100%% \\"q\\" \\`bq\\` back\\\\slash 'it'/Keta View.AppImage")";
// Nemo: a shell single-quoted word (' becomes '\''), % doubled, then the
// key-file escapes.
constexpr auto NemoExecLauncher =
    R"('@DIR@/odd $dir/100%% "q" `bq` back\\slash '\\''it'\\''/Keta View.AppImage')";

constexpr auto FlatpakExec = "flatpak run --file-forwarding com.ketupaview.KetupaView -- @@ %F @@";

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir root;
    if (!root.isValid()) {
        return 2;
    }
    const QString base = QDir(root.path()).canonicalPath();
    // The placeholder replacement assumes nothing in the temporary path
    // itself needs escaping.
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9/._-]+$")).match(base).hasMatch()) {
        QTextStream(stderr) << "SKIP: temporary path needs escaping: " << base << Qt::endl;
        return 0;
    }
    const QString launcherDirectory = base + QLatin1Char('/') + QString::fromUtf8(AwkwardDirectory);
    const QString launcher = launcherDirectory + QStringLiteral("/Keta View.AppImage");
    QDir().mkpath(launcherDirectory);
    {
        QFile file(launcher);
        if (!file.open(QIODevice::WriteOnly) || file.write("#!/bin/sh\n") != 10) {
            return 2;
        }
    }
    QFile::setPermissions(launcher, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                        QFileDevice::ExeOwner);

    IntegrationOptions native;
    native.dataHome = base + QStringLiteral("/data");
    native.executablePath = launcher;
    native.forceFilesystemBackend = true;
    IntegrationOptions flatpak = native;
    flatpak.flatpak = true;
    IntegrationOptions appImage = native;
    appImage.appImage = true;

    const IntegrationCatalog &catalog = integrationCatalog();
    bool ok = check(launcherPath(native) == launcher, QStringLiteral("the awkward launcher exists"));
    const QString desktopExec = QString::fromUtf8(DesktopExecLauncher) + QStringLiteral(" -- %F");
    const QString nemoExec = QString::fromUtf8(NemoExecLauncher) + QStringLiteral(" -- %F");
    const QString nativeIcon = QStringLiteral("ketupaview-menu-") + ownerIdentity(native);
    const QString flatpakId = QString::fromLatin1(flatpakApplicationId);

    const struct {
        IntegrationFeature feature;
        const char *name;
    } groups[] = {{images, "images"}, {archives, "archives"}, {folders, "folders"}};
    for (const auto &group : groups) {
        const QString mimes = joinedMimes(group.feature, catalog);
        const QString filter = group.feature == folders
            ? QStringLiteral("Extensions=dir;")
            : QStringLiteral("Mimetypes=") + mimes;
        const QString name = QString::fromLatin1(group.name);
        ok &= matchesSnapshot(QStringLiteral("Dolphin menu, launcher, ") + name,
                              serviceMenuBody(group.feature, native, catalog),
                              QString::fromUtf8(ServiceMenu),
                              {{QStringLiteral("@MIMES@"), mimes},
                               {QStringLiteral("@ICON@"), nativeIcon},
                               {QStringLiteral("@EXEC@"), desktopExec},
                               {QStringLiteral("@DIR@"), base}},
                              {QStringLiteral("Name")});
        ok &= matchesSnapshot(QStringLiteral("Dolphin menu, Flatpak, ") + name,
                              serviceMenuBody(group.feature, flatpak, catalog),
                              QString::fromUtf8(ServiceMenu),
                              {{QStringLiteral("@MIMES@"), mimes},
                               {QStringLiteral("@ICON@"), flatpakId},
                               {QStringLiteral("@EXEC@"), QString::fromUtf8(FlatpakExec)}},
                              {QStringLiteral("Name")});
        ok &= matchesSnapshot(QStringLiteral("Nemo action, launcher, ") + name,
                              nemoActionBody(group.feature, native, catalog),
                              QString::fromUtf8(NemoAction),
                              {{QStringLiteral("@FILTER@"), filter},
                               {QStringLiteral("@ICON@"), nativeIcon},
                               {QStringLiteral("@EXEC@"), nemoExec},
                               {QStringLiteral("@DIR@"), base}},
                              {QStringLiteral("Name")});
        ok &= matchesSnapshot(QStringLiteral("Nemo action, Flatpak, ") + name,
                              nemoActionBody(group.feature, flatpak, catalog),
                              QString::fromUtf8(NemoAction),
                              {{QStringLiteral("@FILTER@"), filter},
                               {QStringLiteral("@ICON@"), flatpakId},
                               {QStringLiteral("@EXEC@"), QString::fromUtf8(FlatpakExec)}},
                              {QStringLiteral("Name")});
    }

    QString error;
    ok &= check(writeAppImageAssociation(appImage, catalog, true, &error),
                QStringLiteral("the AppImage desktop entry is written: ") + error);
    QFile entry(appImageDesktopPath(appImage));
    const QString entryText = entry.open(QIODevice::ReadOnly) ? withoutOwnershipHeader(entry.readAll())
                                                              : QString();
    const QString launcher64 = QString::fromLatin1(
        launcher.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    ok &= matchesSnapshot(QStringLiteral("AppImage desktop entry"), entryText,
                          QString::fromUtf8(AppImageEntry),
                          {{QStringLiteral("@MIMES@"),
                            catalog.associationMimes.join(QLatin1Char(';')) + QLatin1Char(';')},
                           {QStringLiteral("@ICON@"), appImageIconName(appImage)},
                           {QStringLiteral("@EXEC@"), desktopExec},
                           {QStringLiteral("@LAUNCHER64@"), launcher64},
                           {QStringLiteral("@DIR@"), base}},
                          {QStringLiteral("Comment")});
    // GIO reads the awkward Exec back as the launcher, "--" and the file
    // (through the GLib checker, when CTest passes one).
    const QStringList glibChecker = app.arguments().mid(1);
    if (glibChecker.isEmpty()) {
        QTextStream(stdout) << "SKIP: no Python for the GLib Exec check" << Qt::endl;
    } else {
        QProcess process;
        process.setProcessChannelMode(QProcess::ForwardedChannels);
        process.start(glibChecker.first(),
                      glibChecker.mid(1) << appImageDesktopPath(appImage)
                                         << QStringLiteral("Desktop Entry") << launcher
                                         << base + QStringLiteral("/a b's $x.png"));
        ok &= check(process.waitForFinished(30000) && process.exitStatus() == QProcess::NormalExit &&
                        process.exitCode() == 0,
                    QStringLiteral("GLib reads the AppImage entry's awkward Exec back"));
    }

    // The freedesktop.org validator, where installed, accepts the entry's
    // structure. It gets a plain launcher path: desktop-file-validate 0.23
    // (Ubuntu 18.04) misreads the escaped quotes the awkward path needs,
    // which GLib (above) and newer validators read correctly.
    const QString validator = QStandardPaths::findExecutable(QStringLiteral("desktop-file-validate"));
    if (validator.isEmpty()) {
        QTextStream(stdout) << "SKIP: desktop-file-validate is not installed" << Qt::endl;
    } else {
        const QString plainLauncher = base + QStringLiteral("/plain/KetupaView.AppImage");
        QDir().mkpath(base + QStringLiteral("/plain"));
        QFile plainFile(plainLauncher);
        const bool launcherWritten = plainFile.open(QIODevice::WriteOnly) &&
                                     plainFile.write("#!/bin/sh\n") == 10;
        plainFile.close();
        QFile::setPermissions(plainLauncher, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                                 QFileDevice::ExeOwner);
        IntegrationOptions plain = appImage;
        plain.executablePath = plainLauncher;
        const QString entryPath = base + QStringLiteral("/plain/ketupaview.desktop");
        QFile entryFile(entryPath);
        const bool entryWritten = launcherWritten && entryFile.open(QIODevice::WriteOnly) &&
                                  entryFile.write(appImageDesktopBody(plain, catalog).toUtf8()) > 0;
        entryFile.close();
        QProcess process;
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(validator, {entryPath});
        const bool finished = process.waitForFinished(30000);
        const QString output = QString::fromUtf8(process.readAll());
        ok &= check(entryWritten && finished && process.exitCode() == 0 &&
                        !output.contains(QStringLiteral("error:")),
                    QStringLiteral("desktop-file-validate accepts the AppImage entry ") + output);
    }
    return ok ? 0 : 1;
}
