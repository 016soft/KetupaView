#include "video/flatpak_codec_hint.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

using ketupaview::ui::missingFlatpakCodecExtension;
using ketupaview::ui::withFlatpakCodecHint;

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

} // namespace

int main()
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        std::cerr << "could not create a temporary directory\n";
        return 2;
    }
    const QString extension =
        QStringLiteral("org.freedesktop.Platform.codecs-extra//26.08-extra");
    const QString marker = temporary.filePath(QStringLiteral("flatpak-info"));
    const QString libraries = temporary.filePath(QStringLiteral("usr/lib"));
    const QString mount = libraries + QStringLiteral("/x86_64-linux-gnu/codecs-extra");
    QFile markerFile(marker);
    if (!QDir().mkpath(mount) || !markerFile.open(QIODevice::WriteOnly)) {
        std::cerr << "could not create the fixtures\n";
        return 2;
    }
    markerFile.close();
    bool ok = true;

    ok &= check(missingFlatpakCodecExtension(temporary.filePath(QStringLiteral("absent")),
                                             libraries, extension).isEmpty(),
                "outside a Flatpak nothing is reported missing");
    ok &= check(missingFlatpakCodecExtension(marker, libraries, QString()).isEmpty(),
                "a build without an extension ref has no hint");
    ok &= check(missingFlatpakCodecExtension(marker, libraries, extension) == extension,
                "an empty extension mount point means the extension is missing");
    ok &= check(QDir().mkpath(mount + QStringLiteral("/lib")) &&
                    missingFlatpakCodecExtension(marker, libraries, extension) == extension,
                "an empty lib folder still means the extension is missing");
    QFile library(mount + QStringLiteral("/lib/libavcodec.so.62"));
    ok &= check(library.open(QIODevice::WriteOnly) &&
                    missingFlatpakCodecExtension(marker, libraries, extension).isEmpty(),
                "a mounted extension with libraries is not reported");

    const QString message = QStringLiteral("Cannot create codec");
    ok &= check(withFlatpakCodecHint(message, QString()) == message,
                "without a missing extension the message is unchanged");
    const QString hinted = withFlatpakCodecHint(message, extension);
    ok &= check(hinted.startsWith(message) &&
                    hinted.endsWith(QStringLiteral("\nflatpak install flathub ") + extension),
                "the hint keeps the error and ends with the exact install command");
    ok &= check(missingFlatpakCodecExtension().isEmpty() ||
                    QFile::exists(QStringLiteral("/.flatpak-info")),
                "the live check reports nothing outside a Flatpak");
    return ok ? 0 : 1;
}
