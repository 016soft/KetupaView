#pragma once

#include <ketupaview/core/viewer_command.h>

#include <QString>
#include <QStringList>

namespace ketupaview::ui {

// Navigation-trace vocabulary for viewer commands
// (see docs/developer/benchmarking/navigation-trace.md).
// Names and codes are part of the trace schema; keep them stable.

// Trace command name; commands without a dedicated name are "viewer_action".
[[nodiscard]] QString viewerCommandTraceName(ViewerCommand command);

// Open dialogs begin their trace only after the dialog closes, so time spent
// in the picker is not measured.
[[nodiscard]] bool viewerCommandTracesAfterDialog(ViewerCommand command) noexcept;

// Commands whose trace operation is completed by the work they start
// (navigation, deletion, open dialogs) rather than by the dispatcher.
[[nodiscard]] bool viewerCommandCompletesOwnTrace(ViewerCommand command) noexcept;

// CollectionFormat trace code for an opened source: 0 folder, archive codes
// from collectionFormatTraceCode(), 4 supported image, 5 anything else.
[[nodiscard]] qint64 sourceFormatTraceCode(const QString &path, bool directory,
                                           const QStringList &pageExtensions);

} // namespace ketupaview::ui
