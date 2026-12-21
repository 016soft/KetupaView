#include "linux_external_entries.h"

#include "linux_desktop_entries.h"
#include "linux_owned_files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

namespace ketupaview::platform::linux_detail {
namespace {

// Splits an Exec value (already key-file unescaped) into arguments: spaces
// separate them, double quotes group them, and a backslash in quotes escapes
// the next character.
QStringList desktopExecArguments(const QString &value)
{
    QStringList arguments;
    QString current;
    bool quoted = false;
    bool inArgument = false;
    for (qsizetype index = 0; index < value.size(); ++index) {
        const QChar character = value.at(index);
        if (quoted) {
            if (character == QLatin1Char('\\') && index + 1 < value.size()) {
                current.append(value.at(++index));
            } else if (character == QLatin1Char('"')) {
                quoted = false;
            } else {
                current.append(character);
            }
        } else if (character == QLatin1Char(' ') || character == QLatin1Char('\t')) {
            if (inArgument) {
                arguments.append(current);
                current.clear();
                inArgument = false;
            }
        } else {
            quoted = character == QLatin1Char('"');
            if (!quoted) {
                current.append(character);
            }
            inArgument = true;
        }
    }
    if (inArgument) {
        arguments.append(current);
    }
    return arguments;
}

// The canonical paths of the programs the [Desktop Entry] group's Exec and
// TryExec run, unless the entry is hidden (deleted for this user).
QStringList entryPrograms(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QStringList programs;
    bool desktopEntryGroup = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            desktopEntryGroup = line == QStringLiteral("[Desktop Entry]");
            continue;
        }
        if (!desktopEntryGroup) {
            continue;
        }
        if (line == QStringLiteral("Hidden=true")) {
            return {};
        }
        for (const QString key : {QStringLiteral("Exec="), QStringLiteral("TryExec=")}) {
            if (line.startsWith(key)) {
                const QString program =
                    QFileInfo(desktopExecProgram(
                        keyFileUnescape(QStringView(line).mid(key.size())))).canonicalFilePath();
                if (!program.isEmpty()) {
                    programs.append(program);
                }
            }
        }
    }
    return programs;
}

} // namespace

QString desktopExecProgram(const QString &value)
{
    const QStringList arguments = desktopExecArguments(value);
    qsizetype index = 0;
    if (index < arguments.size() &&
        (arguments.at(index) == QStringLiteral("env") ||
         arguments.at(index).endsWith(QStringLiteral("/env")))) {
        ++index;
    }
    while (index < arguments.size() && arguments.at(index).contains(QLatin1Char('=')) &&
           !arguments.at(index).startsWith(QLatin1Char('/'))) {
        ++index;
    }
    if (index >= arguments.size()) {
        return {};
    }
    // "%%" is a literal percent sign; other % sequences are field codes.
    QString program = arguments.at(index);
    return program.replace(QStringLiteral("%%"), QStringLiteral("%"));
}

QVector<QString> externalAppImageDesktopEntries(const IntegrationOptions &options)
{
    const QString launcher = launcherPath(options);
    if (!options.appImage || launcher.isEmpty()) {
        return {};
    }
    QVector<QString> entries;
    const QDir applications(options.dataHome + QStringLiteral("/applications"));
    for (const QString &name : applications.entryList({QStringLiteral("*.desktop")}, QDir::Files,
                                                      QDir::Name)) {
        const QString path = applications.filePath(name);
        if (!ownerFromHeader(path).isEmpty()) {
            continue;
        }
        if (entryPrograms(path).contains(launcher)) {
            entries.append(path);
        }
    }
    return entries;
}

} // namespace ketupaview::platform::linux_detail
