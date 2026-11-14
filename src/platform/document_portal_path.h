#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

// A sandboxed (Flatpak) app often receives an opened file as a document
// portal path, /run/user/<uid>/doc/<id>/<name>: a folder that holds only that
// one file, so its siblings cannot be listed. The portal records the real
// host path of such a file. When the sandbox can also read that host path
// (the Flatpak has read-only host access), opening it instead restores
// folder navigation.

namespace ketupaview::platform {

// Whether the path lies inside a document portal mount.
[[nodiscard]] bool isDocumentPortalPath(const QString &path);

// Reads the host path the portal recorded for a portal path; empty when the
// portal does not provide one. Injected by tests.
using PortalHostPathReader = std::function<QByteArray(const QString &portalPath)>;

// The host path to open instead of a document portal path, or the path
// unchanged when it is not a portal path, the portal names no host path, or
// that host path is not the same kind of readable entry in this sandbox.
// Touches the file system: call it off the GUI thread.
[[nodiscard]] QString resolveDocumentPortalPath(const QString &path);
[[nodiscard]] QString resolveDocumentPortalPath(const QString &path,
                                                const PortalHostPathReader &readHostPath);

} // namespace ketupaview::platform
