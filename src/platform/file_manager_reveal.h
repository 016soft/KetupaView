#pragma once

#include <QString>

class QObject;

namespace ketupaview::platform {

// Reveals a local file in the platform file manager, falling back to its folder.
void showInFolder(const QString &path, QObject *completionContext);

} // namespace ketupaview::platform
