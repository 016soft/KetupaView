#pragma once

#include "integration_types.h"

#ifdef Q_OS_WIN

namespace ketupaview::platform::windows_detail {

// The Open With registration of a portable KetupaView copy: one ProgID per
// handled extension, listed under the extension's OpenWithProgids, and
// application capabilities under RegisteredApplications. Extension defaults
// and UserChoice are never written. Every ProgID records its owner, so only
// this executable's entries are changed; registrations of a moved copy
// (owner executable missing, ProgIDs unmodified) are removed when this one is
// enabled. An installed KetupaView leaves all of it to the installer.
// Registry access goes through windows_registry, so a RegistryTestScope
// redirects it.
class WindowsPortableAssociation final {
public:
    explicit WindowsPortableAssociation(const IntegrationOptions &options);

    [[nodiscard]] IntegrationState inspect() const;
    // False with `error` set when an entry belongs to someone else, the
    // installer manages the registration, or the registry refuses.
    bool apply(bool enabled, QString *error) const;

private:
    bool enable(QString *error) const;
    bool disable(QString *error) const;
    [[nodiscard]] QString progId(const QString &extension) const;
    [[nodiscard]] bool isOwnedProgId(const QString &path) const;

    QString executable_;
    QString id_;
    bool installed_ = false;
};

} // namespace ketupaview::platform::windows_detail

#endif // Q_OS_WIN
