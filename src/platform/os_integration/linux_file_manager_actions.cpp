#include "linux_file_manager_actions.h"

#include "linux_desktop_entries.h"
#include "linux_managed_icons.h"
#include "linux_owned_files.h"

#include <QCoreApplication>

namespace ketupaview::platform::linux_detail {
namespace {

// Shown by file managers, so it follows the system language.
constexpr const char *ViewWithKetupaView = QT_TRANSLATE_NOOP("OsIntegration", "View with KetupaView");

// The file name shared by a group's Dolphin and Nemo files, without suffix.
QString groupFileBaseName(IntegrationFeature feature)
{
    switch (feature) {
    case IntegrationFeature::ImageAndCbzContextMenu: return QStringLiteral("ketupaview-images-cbz");
    case IntegrationFeature::ZipAnd7zContextMenu: return QStringLiteral("ketupaview-zip-7z");
    case IntegrationFeature::FolderContextMenu: return QStringLiteral("ketupaview-folders");
    case IntegrationFeature::ImageAndCbzAssociation: break;
    }
    return {};
}

// A host file manager cannot execute an /app/bin path inside the Flatpak, so
// the Flatpak entries start the exported application ID and forward the
// selection through the document portal (@@ ... @@).
QString flatpakCommand()
{
    return QStringLiteral("flatpak run --file-forwarding ") +
           QString::fromLatin1(flatpakApplicationId) + QStringLiteral(" -- @@ %F @@");
}

QString menuIcon(const IntegrationOptions &options)
{
    return options.flatpak ? QString::fromLatin1(flatpakApplicationId)
                           : contextMenuIconName(options);
}

} // namespace

QStringList groupMimes(IntegrationFeature feature, const IntegrationCatalog &catalog)
{
    if (feature == IntegrationFeature::ImageAndCbzContextMenu) {
        return catalog.imageMimes;
    }
    if (feature == IntegrationFeature::ZipAnd7zContextMenu) {
        return catalog.archiveMimes;
    }
    return {QStringLiteral("inode/directory")};
}

QString serviceMenuPath(const IntegrationOptions &options, IntegrationFeature feature)
{
    return options.dataHome + QStringLiteral("/kio/servicemenus/") +
           groupFileBaseName(feature) + QStringLiteral(".desktop");
}

QString serviceMenuBody(IntegrationFeature feature, const IntegrationOptions &options,
                        const IntegrationCatalog &catalog)
{
    const QString command = options.flatpak
        ? flatpakCommand()
        : desktopQuote(launcherPath(options)) + QStringLiteral(" -- %F");
    // kio/servicemenus is read by KIO 5.85 and later, including KF6; there
    // the menu must be executable (writeOwned sets the mode) and
    // X-KDE-ServiceTypes is ignored. The key is kept because KF5 before 5.85
    // only lists files that declare it, and only under kservices5/ServiceMenus,
    // so the same file still works when copied there. KetupaView writes only
    // kio/servicemenus (KF6 reads nothing else), so Dolphin on KF5 before
    // 5.85 does not show the entry; docs/developer/os-integration.md.
    return QStringLiteral("[Desktop Entry]\nType=Service\n") +
           QStringLiteral("X-KDE-ServiceTypes=KonqPopupMenu/Plugin\nMimeType=") +
           groupMimes(feature, catalog).join(QLatin1Char(';')) + QStringLiteral(";\n") +
           QStringLiteral("Actions=ViewWithKetupaView;\n\n") +
           QStringLiteral("[Desktop Action ViewWithKetupaView]\n") +
           localizedDesktopKey(QStringLiteral("Name"), ViewWithKetupaView) +
           QStringLiteral("Icon=") + menuIcon(options) + QStringLiteral("\nExec=") +
           command + QLatin1Char('\n');
}

QString nemoActionPath(const IntegrationOptions &options, IntegrationFeature feature)
{
    return options.dataHome + QStringLiteral("/nemo/actions/") +
           groupFileBaseName(feature) + QStringLiteral(".nemo_action");
}

QString nemoActionBody(IntegrationFeature feature, const IntegrationOptions &options,
                       const IntegrationCatalog &catalog)
{
    // Keys from Nemo's sample.nemo_action. Nemo reads Exec as a key-file
    // string, replaces %F (and %% with %) by shell-escaped paths, and splits
    // the result with g_shell_parse_argv: hence a single-quoted launcher.
    QString launcher = shellQuote(launcherPath(options));
    launcher.replace(QLatin1Char('%'), QStringLiteral("%%"));
    const QString command =
        options.flatpak ? flatpakCommand() : launcher + QStringLiteral(" -- %F");
    // Folders use Nemo's documented "dir" extension; the other groups match
    // MIME types (g_content_type_is_a), as Dolphin does.
    const QString filter = feature == IntegrationFeature::FolderContextMenu
        ? QStringLiteral("Extensions=dir;\n")
        : QStringLiteral("Mimetypes=") + groupMimes(feature, catalog).join(QLatin1Char(';')) +
              QStringLiteral(";\n");
    return QStringLiteral("[Nemo Action]\n") +
           localizedDesktopKey(QStringLiteral("Name"), ViewWithKetupaView) +
           QStringLiteral("Exec=") + keyFileEscape(command) + QLatin1Char('\n') +
           QStringLiteral("Icon-Name=") + menuIcon(options) + QLatin1Char('\n') +
           QStringLiteral("Selection=notnone\n") + filter;
}

} // namespace ketupaview::platform::linux_detail
