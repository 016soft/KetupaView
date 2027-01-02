#include "update_release.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <limits>

namespace ketupaview::update {
namespace {

// The website shows the release notes above this line (publish-release.py).
const QString BuildInfoMarker = QStringLiteral("<!-- build-info -->");

bool isSha256Hex(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{64}$"));
    return pattern.match(text).hasMatch();
}

QString digestSha256(const QJsonValue &digest)
{
    const QString text = digest.toString().trimmed().toLower();
    const QString prefix = QStringLiteral("sha256:");
    if (!text.startsWith(prefix)) {
        return {};
    }
    const QString hex = text.mid(prefix.size());
    return isSha256Hex(hex) ? hex : QString();
}

} // namespace

QString Version::toString() const
{
    return QStringLiteral("%1.%2.%3").arg(major).arg(minor).arg(patch);
}

std::optional<Version> parseVersion(const QString &text)
{
    static const QRegularExpression pattern(
        QStringLiteral("^v?(0|[1-9][0-9]{0,4})\\.(0|[1-9][0-9]{0,4})\\.(0|[1-9][0-9]{0,4})$"));
    const QRegularExpressionMatch match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    Version version{match.captured(1).toInt(), match.captured(2).toInt(),
                    match.captured(3).toInt()};
    // The Windows version resource limits each component to 65535.
    constexpr int Maximum = std::numeric_limits<quint16>::max();
    if (version.major > Maximum || version.minor > Maximum || version.patch > Maximum) {
        return std::nullopt;
    }
    return version;
}

QString packageKindId(PackageKind kind)
{
    switch (kind) {
    case PackageKind::WindowsInstaller:
        return QStringLiteral("windows-installer");
    case PackageKind::LinuxAppImage:
        return QStringLiteral("linux-appimage");
    case PackageKind::LinuxAppImageLegacy:
        return QStringLiteral("linux-appimage-legacy");
    case PackageKind::LinuxFlatpak:
        return QStringLiteral("linux-flatpak");
    }
    return {};
}

std::optional<PackageKind> packageKindFromId(const QString &id)
{
    for (const PackageKind kind : {PackageKind::WindowsInstaller, PackageKind::LinuxAppImage,
                                   PackageKind::LinuxAppImageLegacy, PackageKind::LinuxFlatpak}) {
        if (packageKindId(kind) == id) {
            return kind;
        }
    }
    return std::nullopt;
}

QString releaseAssetName(PackageKind kind, const Version &version)
{
    const QString versionText = version.toString();
    switch (kind) {
    case PackageKind::WindowsInstaller:
        return QStringLiteral("KetupaView-%1-Windows-x64-Setup.exe").arg(versionText);
    case PackageKind::LinuxAppImage:
        return QStringLiteral("KetupaView-%1-Linux-x86_64.AppImage").arg(versionText);
    case PackageKind::LinuxAppImageLegacy:
        return QStringLiteral("KetupaView-%1-Linux-x86_64-Legacy.AppImage").arg(versionText);
    case PackageKind::LinuxFlatpak:
        return QStringLiteral("KetupaView-%1-Linux-x86_64.flatpak").arg(versionText);
    }
    return {};
}

std::optional<ReleaseInfo> parseRelease(const QByteArray &json, QString *error,
                                        PrereleasePolicy prereleases)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        *error = QCoreApplication::translate("UpdateRelease", "The release information is not valid JSON.");
        return std::nullopt;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("draft")).toBool() ||
        (prereleases == PrereleasePolicy::Refuse &&
         object.value(QStringLiteral("prerelease")).toBool())) {
        *error = QCoreApplication::translate("UpdateRelease", "The newest release is not a published release.");
        return std::nullopt;
    }
    ReleaseInfo release;
    release.tagName = object.value(QStringLiteral("tag_name")).toString();
    const std::optional<Version> version = parseVersion(release.tagName);
    if (!version || !release.tagName.startsWith(QLatin1Char('v'))) {
        *error = QCoreApplication::translate("UpdateRelease", "The newest release has an unexpected version tag: %1")
                     .arg(release.tagName);
        return std::nullopt;
    }
    release.version = *version;
    release.pageUrl = QUrl(object.value(QStringLiteral("html_url")).toString());
    const QString body = object.value(QStringLiteral("body")).toString();
    const qsizetype marker = body.indexOf(BuildInfoMarker);
    release.notes = (marker < 0 ? body : body.left(marker)).trimmed();
    for (const QJsonValue &value : object.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject assetObject = value.toObject();
        ReleaseAsset asset;
        asset.name = assetObject.value(QStringLiteral("name")).toString();
        asset.apiUrl = QUrl(assetObject.value(QStringLiteral("url")).toString());
        asset.downloadUrl =
            QUrl(assetObject.value(QStringLiteral("browser_download_url")).toString());
        asset.size = assetObject.value(QStringLiteral("size")).toInteger();
        asset.sha256 = digestSha256(assetObject.value(QStringLiteral("digest")));
        if (!asset.name.isEmpty()) {
            release.assets.push_back(std::move(asset));
        }
    }
    return release;
}

std::optional<UpdateOffer> packageOffer(const ReleaseInfo &release, PackageKind kind)
{
    UpdateOffer offer{release, {}, std::nullopt};
    const QString packageName = releaseAssetName(kind, release.version);
    bool packageFound = false;
    for (const ReleaseAsset &asset : release.assets) {
        if (asset.name == packageName && asset.size > 0) {
            offer.package = asset;
            packageFound = true;
        } else if (asset.name == ChecksumsAssetName) {
            offer.checksums = asset;
        }
    }
    return packageFound ? std::optional<UpdateOffer>(std::move(offer)) : std::nullopt;
}

ReleaseEvaluation evaluateRelease(const ReleaseInfo &release, const Version &currentVersion,
                                  std::optional<PackageKind> kind)
{
    if (release.version <= currentVersion) {
        return {};
    }
    if (kind) {
        if (std::optional<UpdateOffer> offer = packageOffer(release, *kind)) {
            return {ReleaseComparison::Newer, std::move(offer)};
        }
    }
    return {ReleaseComparison::NewerWithoutPackage, UpdateOffer{release, {}, std::nullopt}};
}

QHash<QString, QString> parseSha256Sums(const QByteArray &text)
{
    QHash<QString, QString> result;
    QString content = QString::fromUtf8(text);
    if (content.startsWith(QChar(0xFEFF))) {
        content.remove(0, 1);
    }
    static const QRegularExpression line(QStringLiteral("^([0-9A-Fa-f]{64})\\s+\\*?(.+)$"));
    for (const QString &rawLine : content.split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch match = line.match(rawLine.trimmed());
        if (match.hasMatch()) {
            result.insert(match.captured(2).trimmed(), match.captured(1).toLower());
        }
    }
    return result;
}

std::optional<QString> expectedPackageSha256(const UpdateOffer &offer,
                                             const QByteArray &checksumsText, QString *error)
{
    const QString listed = parseSha256Sums(checksumsText).value(offer.package.name);
    const QString &digest = offer.package.sha256;
    if (!listed.isEmpty() && !digest.isEmpty() && listed != digest) {
        *error = QCoreApplication::translate("UpdateRelease", "The release lists two different checksums for %1.")
                     .arg(offer.package.name);
        return std::nullopt;
    }
    if (listed.isEmpty() && digest.isEmpty()) {
        *error = QCoreApplication::translate("UpdateRelease", "The release has no checksum for %1.").arg(offer.package.name);
        return std::nullopt;
    }
    return listed.isEmpty() ? digest : listed;
}

} // namespace ketupaview::update
