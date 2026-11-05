#pragma once

#include <QStringList>

namespace ketupaview::platform {

// File types KetupaView registers with the desktop, read once from the
// embedded :/integration/file-types.json (also used by the packaging scripts
// and the Windows installer). Shared by the Linux and Windows backends.
struct IntegrationCatalog final {
    // "Open with" handler MIME types and extensions.
    QStringList associationMimes;
    QStringList fileHandlerExtensions;
    // "View with KetupaView" context-menu groups.
    QStringList imageExtensions;
    QStringList imageMimes;
    QStringList archiveExtensions;
    QStringList archiveMimes;
};

// Parsed on first use; empty lists if the resource is missing or malformed.
[[nodiscard]] const IntegrationCatalog &integrationCatalog();

} // namespace ketupaview::platform
