#include "document_portal_path.h"

#include <ketupaview/core/log_categories.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#include <QStringList>

#include <sys/xattr.h>
#endif

namespace ketupaview::platform {
namespace {

#ifdef Q_OS_LINUX
// Set by xdg-document-portal since xdg-desktop-portal 1.19.0 (before 1.19.3
// with a trailing NUL, and not on files inside an exported folder). Older
// portals have no equivalent a sandboxed app may query, so there the portal
// path is kept: a known limitation, see docs/developer/os-integration.md.
QByteArray hostPathAttribute(const QString &portalPath)
{
    const QByteArray encodedPath = QFile::encodeName(portalPath);
    QByteArray value(4096, Qt::Uninitialized);
    const ssize_t length = ::getxattr(encodedPath.constData(), "user.document-portal.host-path",
                                      value.data(), static_cast<size_t>(value.size()));
    if (length <= 0) {
        return {};
    }
    value.truncate(length);
    // The value is a path; tolerate a terminating NUL.
    while (value.endsWith('\0')) {
        value.chop(1);
    }
    return value;
}
#endif

} // namespace

bool isDocumentPortalPath(const QString &path)
{
    static const QRegularExpression portalMount(QStringLiteral("^/run/user/[0-9]+/doc/[^/]+/."));
    return portalMount.match(QDir::cleanPath(path)).hasMatch();
}

QString resolveDocumentPortalPath(const QString &path, const PortalHostPathReader &readHostPath)
{
    if (!isDocumentPortalPath(path) || !readHostPath) {
        return path;
    }
    const QString hostPath = QFile::decodeName(readHostPath(path));
    if (!QDir::isAbsolutePath(hostPath) || isDocumentPortalPath(hostPath)) {
        return path;
    }
    // The host path only helps if this sandbox can read it. A file's size
    // guards against a different file mounted at the same path.
    const QFileInfo portal(path);
    const QFileInfo host(hostPath);
    if (!host.exists() || !host.isReadable() || host.isDir() != portal.isDir() ||
        (host.isFile() && host.size() != portal.size())) {
        return path;
    }
    return host.absoluteFilePath();
}

QString resolveDocumentPortalPath(const QString &path)
{
#ifdef Q_OS_LINUX
    return resolveDocumentPortalPath(path, hostPathAttribute);
#else
    return path;
#endif
}

bool runningInFlatpak()
{
    return qEnvironmentVariableIsSet("FLATPAK_ID");
}

bool documentPortalReportsHostPaths()
{
#ifdef Q_OS_LINUX
    static const bool reports = [] {
        const QDBusConnection sessionBus = QDBusConnection::sessionBus();
        if (!sessionBus.isConnected()) {
            return false;
        }
        // An empty request is valid on portals that have the method and fails
        // with UnknownMethod on older ones (such as 1.14 on Ubuntu 22.04 and
        // 1.18 on Ubuntu 24.04). The short timeout bounds the one-time wait
        // when no portal answers.
        QDBusMessage request = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.portal.Documents"),
            QStringLiteral("/org/freedesktop/portal/documents"),
            QStringLiteral("org.freedesktop.portal.Documents"), QStringLiteral("GetHostPaths"));
        request << QStringList();
        const QDBusMessage reply = sessionBus.call(request, QDBus::Block, 2000);
        const bool supported = reply.type() == QDBusMessage::ReplyMessage;
        qCInfo(lcKetupaApp) << "Document portal reports host paths:" << supported
                            << (supported ? QString() : reply.errorName());
        return supported;
    }();
    return reports;
#else
    return false;
#endif
}

bool fileDialogsNeedBuiltInPicker(bool flatpakSandbox, bool portalReportsHostPaths)
{
    return flatpakSandbox && !portalReportsHostPaths;
}

bool fileDialogsNeedBuiltInPicker()
{
    // Only probe the portal inside a Flatpak; elsewhere the decision is false.
    static const bool needed = runningInFlatpak() &&
                               fileDialogsNeedBuiltInPicker(true, documentPortalReportsHostPaths());
    return needed;
}

} // namespace ketupaview::platform
