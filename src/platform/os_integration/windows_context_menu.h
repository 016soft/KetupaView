#pragma once

#include "integration_types.h"

#ifdef Q_OS_WIN

namespace ketupaview::platform::windows_detail {

// The per-user "View with KetupaView" Explorer verbs of one executable, for
// the image/CBZ, ZIP/7z and folder groups. Each verb key records its owner
// and a digest of its values, so only entries this executable wrote are
// ever changed or removed; verbs left behind by a moved portable copy
// (owner executable missing, values unmodified) are cleaned up when the
// group is enabled again. Registry access goes through windows_registry,
// so a RegistryTestScope redirects it.
class WindowsContextMenu final {
public:
    explicit WindowsContextMenu(const IntegrationOptions &options);

    // `feature` is one of the three context-menu groups.
    [[nodiscard]] IntegrationState inspect(IntegrationFeature feature) const;
    // Adds or removes every verb of the group; false with `error` set when
    // a verb belongs to someone else or the registry refuses.
    bool apply(IntegrationFeature feature, bool enabled, QString *error) const;

private:
    [[nodiscard]] QString verbKey(IntegrationFeature feature, const QString &extension) const;
    [[nodiscard]] bool isOwnedVerb(const QString &path) const;
    bool applyVerb(const QString &path, bool enabled, QString *error) const;
    [[nodiscard]] bool staleVerbExists(IntegrationFeature feature,
                                       const QString &extension) const;
    bool removeStaleVerbs(IntegrationFeature feature, const QString &extension,
                          QString *error) const;

    QString executable_;
    QString verbName_;
};

} // namespace ketupaview::platform::windows_detail

#endif // Q_OS_WIN
