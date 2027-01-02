#pragma once

// Talks to the release feed: reads the newest release, small text assets
// (SHA256SUMS.txt) and downloads a package while hashing it.
//
// The feed is GitHub's REST API for 016soft/KetupaView. Two environment
// variables exist for testing before that repository is public:
//   KETUPAVIEW_UPDATE_FEED_URL      another "latest release" URL (https, or
//                                   http on a loopback address for a local
//                                   test server).
//   KETUPAVIEW_UPDATE_GITHUB_TOKEN  a read-only GitHub token. It is sent only
//                                   to the feed's host, never to the hosts
//                                   GitHub redirects downloads to, and is
//                                   never stored.

#include "update_release.h"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

namespace ketupaview::update {

struct UpdateFeedConfig final {
    QUrl latestReleaseUrl;
    QByteArray token;

    [[nodiscard]] static UpdateFeedConfig fromEnvironment();
    // The API's address of one release: ".../latest" becomes ".../tags/vX.Y.Z".
    [[nodiscard]] QUrl releaseUrl(const Version &version) const;
};

// GitHub answers 404 for a repository the caller cannot see (a private one).
enum class FeedError {
    None,
    NotFound,
    Network,
    Invalid,
    Cancelled,
};

class UpdateClient final : public QObject {
public:
    using ReleaseCallback =
        std::function<void(std::optional<ReleaseInfo> release, FeedError error, QString message)>;
    using TextCallback = std::function<void(QByteArray text, QString errorMessage)>;
    using ProgressCallback = std::function<void(qint64 received, qint64 total)>;
    using DownloadCallback = std::function<void(FeedError error, QString errorMessage)>;

    explicit UpdateClient(UpdateFeedConfig config, QObject *parent = nullptr);
    ~UpdateClient() override;

    void fetchLatestRelease(ReleaseCallback done);
    // One published release by its version, prereleases included.
    void fetchRelease(const Version &version, ReleaseCallback done);
    void fetchText(const ReleaseAsset &asset, qint64 maximumBytes, TextCallback done);
    // Writes the asset to destinationPath (replacing it) and checks its size
    // and SHA-256. On any failure the file is removed.
    void download(const ReleaseAsset &asset, const QString &destinationPath,
                  const QString &expectedSha256, ProgressCallback progress,
                  DownloadCallback done);
    // Aborts the current request; its callback reports FeedError::Cancelled.
    void cancel();

    // https anywhere, http only on a loopback address (a local test feed).
    [[nodiscard]] static bool isAllowedUrl(const QUrl &url);

private:
    struct Transfer;

    void fetchReleaseFrom(const QUrl &url, PrereleasePolicy prereleases, ReleaseCallback done);
    void start(Transfer *transfer, const QUrl &url, int redirectsLeft);
    void finish(Transfer *transfer, QNetworkReply *reply);
    // Ends a transfer that failed before (or between) its requests.
    void abandon(Transfer *transfer, FeedError error, const QString &message);
    [[nodiscard]] QUrl assetUrl(const ReleaseAsset &asset) const;

    UpdateFeedConfig config_;
    QNetworkAccessManager *network_ = nullptr;
    QPointer<QNetworkReply> activeReply_;
    Transfer *activeTransfer_ = nullptr;
    bool cancelled_ = false;
};

} // namespace ketupaview::update
