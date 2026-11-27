#include "platform/document_portal_path.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

using ketupaview::platform::documentPortalReportsHostPaths;
using ketupaview::platform::fileDialogsNeedBuiltInPicker;
using ketupaview::platform::isDocumentPortalPath;
using ketupaview::platform::resolveDocumentPortalPath;

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

} // namespace

// Without arguments: the checks that need no portal. With "<portal path>
// <expected host path>": resolve a file really exported by the document
// portal (for example with `flatpak document-export`).
int main(int argc, char **argv)
{
    bool ok = true;
    if (argc == 3) {
        const QString resolved = resolveDocumentPortalPath(QFile::decodeName(argv[1]));
        std::cout << "resolved: " << qPrintable(resolved) << '\n';
        return check(resolved == QFile::decodeName(argv[2]),
                     "an exported document resolves to its host path")
                   ? 0
                   : 1;
    }

    ok &= check(fileDialogsNeedBuiltInPicker(true, false),
                "a Flatpak on a portal without host paths uses the built-in picker");
    ok &= check(!fileDialogsNeedBuiltInPicker(true, true) &&
                    !fileDialogsNeedBuiltInPicker(false, false) &&
                    !fileDialogsNeedBuiltInPicker(false, true),
                "the native picker is kept with a capable portal or outside a Flatpak");
    // The live probe must answer (true or false) without hanging, with or
    // without a session bus; its value depends on the host.
    std::cout << "INFO: document portal reports host paths: "
              << (documentPortalReportsHostPaths() ? "yes" : "no") << '\n';
    ok &= check(documentPortalReportsHostPaths() == documentPortalReportsHostPaths(),
                "the live portal probe answers consistently");

    ok &= check(isDocumentPortalPath(QStringLiteral("/run/user/1000/doc/3f2a9c1b/page.jpg")) &&
                    isDocumentPortalPath(QStringLiteral("/run/user/1000/doc/3f2a9c1b/album/1.png")),
                "files and folders below a document id are portal paths");
    ok &= check(!isDocumentPortalPath(QStringLiteral("/home/user/doc/3f2a9c1b/page.jpg")) &&
                    !isDocumentPortalPath(QStringLiteral("/run/user/1000/doc/3f2a9c1b")) &&
                    !isDocumentPortalPath(QStringLiteral("/run/user/1000/gvfs/share/page.jpg")) &&
                    !isDocumentPortalPath(QString()),
                "ordinary paths and the bare document id are not portal paths");

    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        std::cerr << "could not create a temporary directory\n";
        return 2;
    }
    const QString hostFile = temporary.filePath(QStringLiteral("page.jpg"));
    const QString otherFile = temporary.filePath(QStringLiteral("other.jpg"));
    if (!writeFile(hostFile, "same bytes") || !writeFile(otherFile, "a different length")) {
        std::cerr << "could not write the fixtures\n";
        return 2;
    }
    int reads = 0;
    const auto reader = [&reads](QByteArray value) {
        return [&reads, value](const QString &) {
            ++reads;
            return value;
        };
    };

    ok &= check(resolveDocumentPortalPath(hostFile, reader(QFile::encodeName(otherFile))) ==
                        hostFile && reads == 0,
                "a path outside the portal is returned unchanged without asking the portal");

    // No portal mount exists in a test: the portal side of the size and kind
    // comparison is a missing file, so only the rejections can be exercised
    // with a real portal-shaped path.
    const QString portalPath = QStringLiteral("/run/user/1000/doc/3f2a9c1b/page.jpg");
    ok &= check(resolveDocumentPortalPath(portalPath, reader(QByteArray())) == portalPath,
                "a portal without a recorded host path keeps the portal path");
    ok &= check(resolveDocumentPortalPath(portalPath, reader("relative/page.jpg")) == portalPath,
                "a relative host path is ignored");
    ok &= check(resolveDocumentPortalPath(
                        portalPath, reader(QFile::encodeName(temporary.filePath(
                                        QStringLiteral("missing.jpg"))))) == portalPath,
                "a host path this sandbox cannot see keeps the portal path");
    ok &= check(resolveDocumentPortalPath(
                        portalPath, reader("/run/user/1000/doc/aaaa/page.jpg")) == portalPath,
                "a host path that is itself a portal path is ignored");
    ok &= check(resolveDocumentPortalPath(portalPath, reader(QFile::encodeName(hostFile))) ==
                        portalPath,
                "a host file whose size differs from the portal file is not trusted");
    ok &= check(resolveDocumentPortalPath(portalPath, {}) == portalPath,
                "without a reader the portal path is kept");
    ok &= check(resolveDocumentPortalPath(portalPath) == portalPath,
                "the live lookup leaves an unreadable portal path unchanged");

    return ok ? 0 : 1;
}
