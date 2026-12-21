#pragma once

#include <QString>
#include <QVector>

namespace ketupaview::platform {

enum class IntegrationFeature {
    ImageAndCbzAssociation,
    ImageAndCbzContextMenu,
    ZipAnd7zContextMenu,
    FolderContextMenu
};

enum class IntegrationStatus {
    Available,
    Enabled,
    PackageManaged,
    NeedsPermission,
    NeedsRepair,
    Unsupported,
    Conflict,
    // Written by another KetupaView installation; enabling here takes it over.
    OtherInstallation,
    // Provided by another tool, such as an AppImage manager's menu entry.
    OtherTool
};

struct IntegrationState final {
    IntegrationFeature feature;
    IntegrationStatus status = IntegrationStatus::Unsupported;
    bool enabled = false;
    bool canModify = false;
    QString explanation;
};

struct IntegrationRequest final {
    IntegrationFeature feature;
    bool enabled = false;
};

struct IntegrationResult final {
    IntegrationFeature feature;
    bool success = false;
    QString diagnostic;
};

struct IntegrationOptions final {
    // Empty paths use the live platform locations. Tests inject temporary roots.
    QString dataHome;
    // Caja reads its scripts from the config home. Left empty while dataHome
    // is injected, it stays inside dataHome ("<dataHome>/.config-home"), so a
    // test that only isolates the data home never reaches the live ~/.config.
    QString configHome;
    QString executablePath;
    QString registryTestFile;
    bool forceFilesystemBackend = false;
    bool appImage = false;
    bool flatpak = false;
    bool snap = false;
    bool packageManagedDesktop = false;
    bool windowsInstalled = false;
};

} // namespace ketupaview::platform
