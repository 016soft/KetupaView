#pragma once

// What a published KetupaView release offers this installation: version
// comparison, the GitHub release JSON, the package file names and the
// SHA256SUMS.txt checksums. No network or file access; see UpdateClient.

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QUrl>

#include <compare>
#include <optional>

namespace ketupaview::update {

struct Version final {
    int major = 0;
    int minor = 0;
    int patch = 0;

    auto operator<=>(const Version &) const = default;
    [[nodiscard]] QString toString() const;
};

// "MAJOR.MINOR.PATCH" or "vMAJOR.MINOR.PATCH" without leading zeroes, the
// contract of docs/developer/releasing.md. Anything else (prerelease suffixes
// too) is rejected rather than guessed.
[[nodiscard]] std::optional<Version> parseVersion(const QString &text);

// The packages that look for their own new version. All but the Flatpak can
// replace themselves (InstalledPackage::replacesItself). The ids are the package keys of
// scripts/publish-release.py and the "package" of the AppImage marker file.
enum class PackageKind {
    WindowsInstaller,
    LinuxAppImage,
    LinuxAppImageLegacy,
    LinuxFlatpak,
};

[[nodiscard]] QString packageKindId(PackageKind kind);
[[nodiscard]] std::optional<PackageKind> packageKindFromId(const QString &id);
// The release file name publish-release.py gives the package (its PACKAGES
// table; the website matches the same names).
[[nodiscard]] QString releaseAssetName(PackageKind kind, const Version &version);
inline const QString ChecksumsAssetName = QStringLiteral("SHA256SUMS.txt");

struct ReleaseAsset final {
    QString name;
    // The REST API URL: downloads with a token (a private repository).
    QUrl apiUrl;
    // The public download URL: downloads without a token.
    QUrl downloadUrl;
    qint64 size = 0;
    // Lower-case hex from GitHub's "digest" ("sha256:..."); empty when absent.
    QString sha256;
};

struct ReleaseInfo final {
    Version version;
    QString tagName;
    QUrl pageUrl;
    // The part of the release body above publish-release.py's build-info
    // marker: the changelog written for users.
    QString notes;
    QList<ReleaseAsset> assets;
};

enum class PrereleasePolicy {
    Refuse,
    Accept,
};

// Parses one GitHub REST "release" object. Drafts, prereleases (unless
// accepted) and tags that are not vMAJOR.MINOR.PATCH are refused with a
// message in *error.
[[nodiscard]] std::optional<ReleaseInfo>
parseRelease(const QByteArray &json, QString *error,
             PrereleasePolicy prereleases = PrereleasePolicy::Refuse);

struct UpdateOffer final {
    ReleaseInfo release;
    ReleaseAsset package;
    std::optional<ReleaseAsset> checksums;
};

enum class ReleaseComparison {
    UpToDate,
    Newer,
    // A newer release exists but does not contain this package.
    NewerWithoutPackage,
};

struct ReleaseEvaluation final {
    ReleaseComparison comparison = ReleaseComparison::UpToDate;
    std::optional<UpdateOffer> offer;
};

// The release's file for this package, whatever its version; nullopt when the
// release does not contain one.
[[nodiscard]] std::optional<UpdateOffer> packageOffer(const ReleaseInfo &release, PackageKind kind);

[[nodiscard]] ReleaseEvaluation evaluateRelease(const ReleaseInfo &release,
                                                const Version &currentVersion,
                                                std::optional<PackageKind> kind);

// `sha256sum` output -> {file name: lower-case hex}. Lines that are not a
// 64-digit hash and a name are ignored; a UTF-8 BOM and "*name" are accepted.
[[nodiscard]] QHash<QString, QString> parseSha256Sums(const QByteArray &text);

// The hash the package must have: GitHub's digest and SHA256SUMS.txt must
// agree when both are present; at least one is required.
[[nodiscard]] std::optional<QString> expectedPackageSha256(const UpdateOffer &offer,
                                                          const QByteArray &checksumsText,
                                                          QString *error);

} // namespace ketupaview::update
