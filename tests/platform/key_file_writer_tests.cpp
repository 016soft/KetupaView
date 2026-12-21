// KeyFileWriter: the exact text it writes, its escapes, how it refuses
// misuse, and a round trip of awkward values through real readers: GLib
// (through a Python checker, as GIO and Nemo read these files) and, when it
// is installed, KDE's KConfig (kreadconfig6, as Dolphin reads service menus).
// Files go to a temporary directory only.

#include "platform/os_integration/key_file_writer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

#include <functional>
#include <utility>

using ketupaview::platform::linux_detail::KeyFileWriter;

namespace {

bool check(bool condition, const QString &message)
{
    QTextStream stream(condition ? stdout : stderr);
    stream << (condition ? "PASS: " : "FAIL: ") << message << Qt::endl;
    return condition;
}

bool writes(const KeyFileWriter &file, const QString &expected, const QString &message)
{
    if (file.text() != expected || !file.isValid()) {
        QTextStream(stderr) << "--- expected\n" << expected << "--- actual\n" << file.text()
                            << "--- error: " << file.error() << Qt::endl;
    }
    return check(file.text() == expected && file.isValid(), message);
}

// A misuse leaves the text as it was and records its error.
bool refuses(const std::function<void(KeyFileWriter &)> &misuse, const QString &errorPart,
             const QString &message)
{
    KeyFileWriter file;
    file.group(u"Group");
    file.set(u"Before", u"kept");
    const QString before = file.text();
    misuse(file);
    if (!file.error().contains(errorPart)) {
        QTextStream(stderr) << "error: " << file.error() << Qt::endl;
    }
    return check(!file.isValid() && file.error().contains(errorPart) && file.text() == before,
                 message);
}

bool exactText()
{
    bool ok = true;
    {
        KeyFileWriter file;
        file.group(u"Desktop Entry");
        file.set(u"Type", u"Service");
        file.setList(u"MimeType", {QStringLiteral("image/png"), QStringLiteral("image/jpeg")});
        file.group(u"Desktop Action View");
        file.set(u"Exec", u"viewer -- %F");
        ok &= writes(file,
                     QStringLiteral("[Desktop Entry]\nType=Service\nMimeType=image/png;image/jpeg;\n"
                                    "\n[Desktop Action View]\nExec=viewer -- %F\n"),
                     QStringLiteral("groups, keys and lists in order; an empty line between groups"));
    }
    {
        KeyFileWriter file;
        file.group(u"G");
        file.set(u"Backslash", u"a\\b");
        file.set(u"Controls", u"1\n2\t3\r4");
        file.set(u"Spaces", u"  two leading, inner  kept, trailing  ");
        file.set(u"OnlySpaces", u"   ");
        file.set(u"Empty", u"");
        file.set(u"Raw", u"a=b #c [d] ;e; $f %g \"h\" 'i' `j`");
        file.set(u"Unicode", u"Képnéző 画像ビューア");
        ok &= writes(file,
                     QStringLiteral("[G]\nBackslash=a\\\\b\nControls=1\\n2\\t3\\r4\n"
                                    "Spaces=\\s\\stwo leading, inner  kept, trailing\\s\\s\n"
                                    "OnlySpaces=\\s\\s\\s\nEmpty=\n"
                                    "Raw=a=b #c [d] ;e; $f %g \"h\" 'i' `j`\n") +
                         QString::fromUtf8("Unicode=Képnéző 画像ビューア\n"),
                     QStringLiteral("string values: \\\\ \\n \\t \\r and outer spaces escaped, the rest raw"));
    }
    {
        KeyFileWriter file;
        file.group(u"G");
        file.setList(u"Items", {QStringLiteral("a;b"), QStringLiteral("c\\d"),
                                QStringLiteral(" e "), QString()});
        file.setList(u"None", {});
        ok &= writes(file, QStringLiteral("[G]\nItems=a\\;b;c\\\\d;\\se\\s;;\nNone=\n"),
                     QStringLiteral("list items escape ';' too, each ends with ';'"));
    }
    {
        KeyFileWriter file;
        file.group(u"G");
        file.setLocalized(u"Name", u"View", {{QStringLiteral("de"), QStringLiteral("Ansehen")},
                                             {QStringLiteral("pt_BR"), QStringLiteral("a\\b ")},
                                             {QStringLiteral("sr@latin"), QStringLiteral("x")}});
        file.set(u"Next", u"1");
        ok &= writes(file,
                     QStringLiteral("[G]\nName=View\nName[de]=Ansehen\nName[pt_BR]=a\\\\b\\s\n"
                                    "Name[sr@latin]=x\nNext=1\n"),
                     QStringLiteral("translations follow their key, escaped like any value"));
    }
    ok &= check(KeyFileWriter::escapeValue(u" a;b ") == QStringLiteral("\\sa;b\\s") &&
                    KeyFileWriter::escapeListItem(u" a;b ") == QStringLiteral("\\sa\\;b\\s"),
                QStringLiteral("escapeValue keeps ';', escapeListItem escapes it"));
    return ok;
}

bool misuse()
{
    bool ok = true;
    {
        KeyFileWriter file;
        file.set(u"Key", u"value");
        ok &= check(!file.isValid() && file.text().isEmpty() &&
                        file.error().contains(QStringLiteral("before any group")),
                    QStringLiteral("a key before any group is refused"));
    }
    for (const QString &key : {QString(), QStringLiteral("Two words"), QStringLiteral("A=B"),
                               QStringLiteral("Name[de]"), QStringLiteral("Ké"),
                               QStringLiteral("Tab\t")}) {
        ok &= refuses([&](KeyFileWriter &file) { file.set(key, u"v"); },
                      QStringLiteral("invalid key"),
                      QStringLiteral("key \"%1\" is refused").arg(key));
    }
    for (const QString &locale : {QStringLiteral("d"), QStringLiteral("de-DE"),
                                  QStringLiteral("de]"), QStringLiteral("de DE")}) {
        KeyFileWriter file;
        file.group(u"G");
        file.setLocalized(u"Name", u"v", {{locale, QStringLiteral("t")}});
        ok &= check(file.text() == QStringLiteral("[G]\nName=v\n") &&
                        file.error().contains(QStringLiteral("invalid key")),
                    QStringLiteral("locale \"%1\" is refused").arg(locale));
    }
    {
        KeyFileWriter file;
        file.group(u"G");
        file.setLocalized(u"Name", u"v", {{QStringLiteral("de-DE"), QStringLiteral("t")},
                                          {QStringLiteral("de"), QStringLiteral("u")}});
        ok &= check(file.text() == QStringLiteral("[G]\nName=v\nName[de]=u\n") &&
                        file.error() == QStringLiteral("invalid key \"Name[de-DE]\""),
                    QStringLiteral("an invalid locale drops only its own line"));
    }
    ok &= refuses([](KeyFileWriter &file) { file.set(u"Before", u"again"); },
                  QStringLiteral("written twice"), QStringLiteral("a repeated key is refused"));
    ok &= refuses([](KeyFileWriter &file) { file.group(u"Group"); },
                  QStringLiteral("written twice"), QStringLiteral("a repeated group is refused"));
    for (const QString &group : {QString(), QStringLiteral("a]b"), QStringLiteral("a[b"),
                                 QStringLiteral("line\nbreak"), QStringLiteral("Ké")}) {
        ok &= refuses([&](KeyFileWriter &file) { file.group(group); },
                      QStringLiteral("invalid group"),
                      QStringLiteral("group name \"%1\" is refused").arg(group));
    }
    const QString withNul = QStringLiteral("a") + QChar() + QStringLiteral("b");
    ok &= refuses([&](KeyFileWriter &file) { file.set(u"Nul", withNul); },
                  QStringLiteral("NUL"), QStringLiteral("a NUL in a value is refused"));
    ok &= refuses([&](KeyFileWriter &file) { file.setList(u"Nul", {withNul}); },
                  QStringLiteral("NUL"), QStringLiteral("a NUL in a list item is refused"));
    {
        KeyFileWriter file;
        file.group(u"G");
        file.set(u"A", u"1");
        file.set(u"A", u"2");
        file.set(u"Bad key", u"3");
        file.set(u"B", u"4");
        ok &= check(file.text() == QStringLiteral("[G]\nA=1\nB=4\n") &&
                        file.error().contains(QStringLiteral("written twice")),
                    QStringLiteral("the first error is kept and later valid keys are written"));
    }
    {
        KeyFileWriter file;
        file.group(u"One");
        file.set(u"Key", u"1");
        file.group(u"Bad]");
        file.set(u"Lost", u"2");
        file.group(u"One");
        file.set(u"Lost", u"3");
        ok &= check(file.text() == QStringLiteral("[One]\nKey=1\n") &&
                        file.error().contains(QStringLiteral("invalid group")),
                    QStringLiteral("keys after a refused group are dropped, not added to the one before"));
    }
    {
        KeyFileWriter file;
        file.group(u"One");
        file.set(u"Key", u"1");
        file.group(u"Two");
        file.set(u"Key", u"2");
        ok &= check(file.isValid(), QStringLiteral("the same key may appear in another group"));
    }
    return ok;
}

// Awkward values every reader must get back unchanged.
const QStringList &awkwardValues()
{
    static const QStringList values = {
        QStringLiteral("plain"),
        QStringLiteral("back\\slash and \\n literal"),
        QStringLiteral("line\nbreak"),
        QStringLiteral("tab\tinside"),
        QStringLiteral("  leading spaces"),
        QStringLiteral("trailing spaces  "),
        QStringLiteral("   "),
        QStringLiteral("semi;colon"),
        QStringLiteral("a=b #c [d] $HOME %F \"q\" 'q' `q`"),
        QStringLiteral("\"/odd \\\\$dir/100%% \\\\\"q\\\\\"\" -- %F"),
        QString::fromUtf8("Képnéző 画像ビューア"),
        QString(),
    };
    return values;
}

bool roundTrip(const QString &directory, const QStringList &glibChecker)
{
    KeyFileWriter file;
    QJsonArray expectations;
    file.group(u"Desktop Entry");
    const QStringList &values = awkwardValues();
    for (qsizetype index = 0; index < values.size(); ++index) {
        const QString key = QStringLiteral("Value%1").arg(index);
        file.set(key, values.at(index));
        expectations.append(QJsonObject{{QStringLiteral("group"), QStringLiteral("Desktop Entry")},
                                        {QStringLiteral("key"), key},
                                        {QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("value"), values.at(index)}});
    }
    const QStringList listItems = {QStringLiteral("a;b"), QStringLiteral("c\\d"),
                                   QStringLiteral(" e "), QStringLiteral("image/png")};
    file.setList(u"List", listItems);
    expectations.append(QJsonObject{{QStringLiteral("group"), QStringLiteral("Desktop Entry")},
                                    {QStringLiteral("key"), QStringLiteral("List")},
                                    {QStringLiteral("type"), QStringLiteral("list")},
                                    {QStringLiteral("value"), QJsonArray::fromStringList(listItems)}});
    file.group(u"Desktop Action View");
    file.setLocalized(u"Name", u"View", {{QStringLiteral("de"), QStringLiteral(" An\\sehen\n")},
                                         {QStringLiteral("ja"), QString::fromUtf8("表示")}});
    for (const auto &[locale, value] : {std::pair{QStringLiteral("de"), QStringLiteral(" An\\sehen\n")},
                                        std::pair{QStringLiteral("ja"), QString::fromUtf8("表示")},
                                        std::pair{QStringLiteral("fr"), QStringLiteral("View")}}) {
        expectations.append(QJsonObject{{QStringLiteral("group"), QStringLiteral("Desktop Action View")},
                                        {QStringLiteral("key"), QStringLiteral("Name")},
                                        {QStringLiteral("type"), QStringLiteral("locale")},
                                        {QStringLiteral("locale"), locale},
                                        {QStringLiteral("value"), value}});
    }
    bool ok = check(file.isValid(), QStringLiteral("the round-trip file is valid: ") + file.error());

    const QString path = directory + QStringLiteral("/roundtrip.desktop");
    const QString expectationsPath = directory + QStringLiteral("/roundtrip.json");
    QFile output(path);
    QFile json(expectationsPath);
    ok &= check(output.open(QIODevice::WriteOnly) && output.write(file.toUtf8()) >= 0 &&
                    json.open(QIODevice::WriteOnly) &&
                    json.write(QJsonDocument(expectations).toJson()) >= 0,
                QStringLiteral("the round-trip files are written"));
    output.close();
    json.close();

    // Readers run with their own empty XDG directories.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME"}) {
        const QString isolated = directory + QLatin1Char('/') + QString::fromLatin1(name);
        QDir().mkpath(isolated);
        environment.insert(QString::fromLatin1(name), isolated);
    }

    if (glibChecker.isEmpty()) {
        QTextStream(stdout) << "SKIP: no Python for the GLib round trip" << Qt::endl;
    } else {
        QProcess process;
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::ForwardedChannels);
        process.start(glibChecker.first(), glibChecker.mid(1) << path << expectationsPath);
        ok &= check(process.waitForFinished(30000) && process.exitStatus() == QProcess::NormalExit &&
                        process.exitCode() == 0,
                    QStringLiteral("GLib reads every value back unchanged"));
    }

    const QString kreadconfig = QStandardPaths::findExecutable(QStringLiteral("kreadconfig6"));
    if (kreadconfig.isEmpty()) {
        QTextStream(stdout) << "SKIP: kreadconfig6 is not installed (KConfig round trip)" << Qt::endl;
        return ok;
    }
    for (qsizetype index = 0; index < values.size(); ++index) {
        QProcess process;
        process.setProcessEnvironment(environment);
        process.start(kreadconfig, {QStringLiteral("--file"), path, QStringLiteral("--group"),
                                    QStringLiteral("Desktop Entry"), QStringLiteral("--key"),
                                    QStringLiteral("Value%1").arg(index)});
        QString read;
        if (process.waitForFinished(30000)) {
            read = QString::fromUtf8(process.readAllStandardOutput());
            read.chop(read.endsWith(QLatin1Char('\n')) ? 1 : 0);
        }
        ok &= check(read == values.at(index),
                    QStringLiteral("KConfig reads Value%1 back unchanged (got \"%2\")")
                        .arg(index)
                        .arg(read));
    }
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!directory.isValid()) {
        return 2;
    }
    // Arguments: the Python command for the GLib checker, if any.
    const QStringList glibChecker = app.arguments().mid(1);
    bool ok = exactText();
    ok &= misuse();
    ok &= roundTrip(directory.path(), glibChecker);
    return ok ? 0 : 1;
}
