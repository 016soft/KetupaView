#include "flatpak_codec_hint.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#ifndef KETUPAVIEW_FLATPAK_CODEC_EXTENSION
#define KETUPAVIEW_FLATPAK_CODEC_EXTENSION ""
#endif

namespace ketupaview::ui {

QString missingFlatpakCodecExtension(const QString &flatpakInfoPath,
                                     const QString &runtimeLibraryDirectory,
                                     const QString &extensionRef)
{
    if (extensionRef.isEmpty() || !QFileInfo::exists(flatpakInfoPath)) {
        return {};
    }
    // The runtime mounts the extension at lib/<triplet>/codecs-extra and
    // loads its libraries from the "lib" folder inside. Without the
    // extension that folder is missing or empty.
    const QDir libraries(runtimeLibraryDirectory);
    for (const QString &triplet : libraries.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir extensionLibraries(
            libraries.filePath(triplet + QStringLiteral("/codecs-extra/lib")));
        if (extensionLibraries.exists() &&
            !extensionLibraries.isEmpty(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            return {};
        }
    }
    return extensionRef;
}

QString missingFlatpakCodecExtension()
{
    return missingFlatpakCodecExtension(QStringLiteral("/.flatpak-info"),
                                        QStringLiteral("/usr/lib"),
                                        QStringLiteral(KETUPAVIEW_FLATPAK_CODEC_EXTENSION));
}

QString withFlatpakCodecHint(const QString &message, const QString &missingExtension)
{
    if (missingExtension.isEmpty()) {
        return message;
    }
    //: %1 is a command line the user can copy; keep it on its own line.
    return message + QStringLiteral("\n\n") +
           QCoreApplication::translate(
               "FlatpakCodecHint",
               "H.264 and HEVC videos need the Flatpak codec extension, which is not "
               "installed. Install it in a terminal, then restart KetupaView:\n%1")
               .arg(QStringLiteral("flatpak install flathub ") + missingExtension);
}

} // namespace ketupaview::ui
