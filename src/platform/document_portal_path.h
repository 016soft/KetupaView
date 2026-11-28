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

// Whether this process runs inside a Flatpak sandbox.
[[nodiscard]] bool runningInFlatpak();

// Whether the host's document portal can report the real path of a document
// (xdg-desktop-portal 1.19.0+, which added both the host-path attribute and
// the Documents.GetHostPaths method). Probed once by calling GetHostPaths
// with no documents; the answer is cached. False outside Linux.
[[nodiscard]] bool documentPortalReportsHostPaths();

// Whether the Open image/folder pickers should use Qt's built-in dialog
// instead of the portal file chooser. Inside a Flatpak with host read access,
// the portal chooser returns document portal paths; when the portal cannot
// map those back to the real path, the opened file or folder has no
// siblings, so previous/next collection navigation is lost. Qt's own dialog
// browses the host file system through the sandbox and returns real paths.
[[nodiscard]] bool fileDialogsNeedBuiltInPicker(bool flatpakSandbox, bool portalReportsHostPaths);
// The same decision for the running process (cached after the first call).
[[nodiscard]] bool fileDialogsNeedBuiltInPicker();

} // namespace ketupaview::platform
