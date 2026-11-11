#include "viewer_command_trace.h"

#include "../image/image_decoder.h"

#include <ketupaview/archive/archive_format.h>

#include <QFileInfo>

namespace ketupaview::ui {

QString viewerCommandTraceName(ViewerCommand command)
{
    switch (command) {
    case ViewerCommand::OpenImage: return QStringLiteral("open_image");
    case ViewerCommand::OpenFolder: return QStringLiteral("open_folder");
    case ViewerCommand::OpenAsNewInstance: return QStringLiteral("open_as_new_instance");
    case ViewerCommand::CloseCurrentSource: return QStringLiteral("close_current_source");
    case ViewerCommand::DeleteCurrentFile: return QStringLiteral("delete_current_file");
    case ViewerCommand::PreviousPage: return QStringLiteral("previous_page");
    case ViewerCommand::NextPage: return QStringLiteral("next_page");
    case ViewerCommand::PreviousCollection: return QStringLiteral("previous_collection");
    case ViewerCommand::NextCollection: return QStringLiteral("next_collection");
    default: return QStringLiteral("viewer_action");
    }
}

bool viewerCommandTracesAfterDialog(ViewerCommand command) noexcept
{
    return command == ViewerCommand::OpenImage || command == ViewerCommand::OpenFolder;
}

bool viewerCommandCompletesOwnTrace(ViewerCommand command) noexcept
{
    return viewerCommandTracesAfterDialog(command) ||
           command == ViewerCommand::DeleteCurrentFile ||
           command == ViewerCommand::PreviousPage || command == ViewerCommand::NextPage ||
           command == ViewerCommand::PreviousCollection ||
           command == ViewerCommand::NextCollection;
}

qint64 sourceFormatTraceCode(const QString &path, bool directory,
                             const QStringList &pageExtensions)
{
    if (directory) {
        return 0;
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    const auto archiveFormat = ketupaview::archive::archiveFormatForPath(path);
    if (ketupaview::archive::isArchiveFormat(archiveFormat)) {
        return ketupaview::archive::collectionFormatTraceCode(archiveFormat);
    }
    if (pageExtensions.contains(suffix)) {
        return 4;
    }
    return 5;
}

} // namespace ketupaview::ui
