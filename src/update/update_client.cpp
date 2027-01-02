#include "update_client.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#if QT_CONFIG(ssl)
#include <QSslSocket>
#endif

#include <memory>

namespace ketupaview::update {
namespace {

const QUrl DefaultLatestReleaseUrl(
    QStringLiteral("https://api.github.com/repos/016soft/KetupaView/releases/latest"));
constexpr int TransferTimeoutMilliseconds = 30000;
constexpr int MaximumRedirects = 5;
constexpr qint64 MaximumReleaseJsonBytes = 2 * 1024 * 1024;
const QByteArray GitHubJson("application/vnd.github+json");
const QByteArray OctetStream("application/octet-stream");

bool isRedirect(int status)
{
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

} // namespace

struct UpdateClient::Transfer {
    QByteArray accept;
    qint64 maximumBytes = 0;
    qint64 received = 0;
    QByteArray body;
    // Set for a download to a file.
    std::unique_ptr<QFile> file;
    QCryptographicHash hash{QCryptographicHash::Sha256};
    qint64 expectedSize = 0;
    QString expectedSha256;
    ProgressCallback progress;
    std::function<void(Transfer &, FeedError, QString)> complete;
};

UpdateFeedConfig UpdateFeedConfig::fromEnvironment()
{
    UpdateFeedConfig config;
    const QString feed = qEnvironmentVariable("KETUPAVIEW_UPDATE_FEED_URL").trimmed();
    config.latestReleaseUrl = feed.isEmpty() ? DefaultLatestReleaseUrl : QUrl(feed);
    config.token = qEnvironmentVariable("KETUPAVIEW_UPDATE_GITHUB_TOKEN").trimmed().toUtf8();
    return config;
}

QUrl UpdateFeedConfig::releaseUrl(const Version &version) const
{
    QUrl url = latestReleaseUrl;
    QString path = url.path();
    const QString latest = QStringLiteral("latest");
    if (path.endsWith(QLatin1Char('/') + latest)) {
        path.chop(latest.size());
        url.setPath(path + QStringLiteral("tags/v") + version.toString());
    }
    return url;
}

UpdateClient::UpdateClient(UpdateFeedConfig config, QObject *parent)
    : QObject(parent)
    , config_(std::move(config))
    , network_(new QNetworkAccessManager(this))
{
}

UpdateClient::~UpdateClient()
{
    // Aborting would report into an owner that is being destroyed: drop the
    // request silently instead, and the partial download with it.
    if (activeReply_) {
        disconnect(activeReply_, nullptr, this, nullptr);
        activeReply_->abort();
    }
    if (activeTransfer_ != nullptr && activeTransfer_->file) {
        activeTransfer_->file->close();
        activeTransfer_->file->remove();
    }
    delete activeTransfer_;
}

bool UpdateClient::isAllowedUrl(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty()) {
        return false;
    }
    if (url.scheme() == QStringLiteral("https")) {
        return true;
    }
    const QHostAddress address(url.host());
    return url.scheme() == QStringLiteral("http") &&
           (address.isLoopback() || url.host() == QStringLiteral("localhost"));
}

void UpdateClient::fetchLatestRelease(ReleaseCallback done)
{
    fetchReleaseFrom(config_.latestReleaseUrl, PrereleasePolicy::Refuse, std::move(done));
}

void UpdateClient::fetchRelease(const Version &version, ReleaseCallback done)
{
    fetchReleaseFrom(config_.releaseUrl(version), PrereleasePolicy::Accept, std::move(done));
}

void UpdateClient::fetchReleaseFrom(const QUrl &url, PrereleasePolicy prereleases,
                                    ReleaseCallback done)
{
    auto transfer = new Transfer;
    transfer->accept = GitHubJson;
    transfer->maximumBytes = MaximumReleaseJsonBytes;
    transfer->complete = [done = std::move(done), prereleases](Transfer &finished, FeedError error,
                                                               QString message) {
        if (error != FeedError::None) {
            done(std::nullopt, error, message);
            return;
        }
        std::optional<ReleaseInfo> release = parseRelease(finished.body, &message, prereleases);
        done(std::move(release), release ? FeedError::None : FeedError::Invalid, message);
    };
    start(transfer, url, MaximumRedirects);
}

void UpdateClient::fetchText(const ReleaseAsset &asset, qint64 maximumBytes, TextCallback done)
{
    auto transfer = new Transfer;
    transfer->accept = OctetStream;
    transfer->maximumBytes = maximumBytes;
    transfer->complete = [done = std::move(done)](Transfer &finished, FeedError error,
                                                  const QString &message) {
        done(error == FeedError::None ? finished.body : QByteArray(), message);
    };
    start(transfer, assetUrl(asset), MaximumRedirects);
}

void UpdateClient::download(const ReleaseAsset &asset, const QString &destinationPath,
                            const QString &expectedSha256, ProgressCallback progress,
                            DownloadCallback done)
{
    auto transfer = new Transfer;
    transfer->accept = OctetStream;
    transfer->maximumBytes = asset.size;
    transfer->expectedSize = asset.size;
    transfer->expectedSha256 = expectedSha256;
    transfer->progress = std::move(progress);
    transfer->file = std::make_unique<QFile>(destinationPath);
    transfer->complete = [done = std::move(done)](Transfer &finished, FeedError error,
                                                  QString message) {
        QFile &file = *finished.file;
        file.close();
        if (error == FeedError::None && finished.received != finished.expectedSize) {
            error = FeedError::Invalid;
            message = QCoreApplication::translate("UpdateClient", "The download is incomplete.");
        }
        if (error == FeedError::None &&
            QString::fromLatin1(finished.hash.result().toHex()) != finished.expectedSha256) {
            error = FeedError::Invalid;
            message = QCoreApplication::translate("UpdateClient", "The downloaded file does not match the release checksum.");
        }
        if (error != FeedError::None) {
            file.remove();
        }
        done(error, message);
    };
    if (!transfer->file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString message = QCoreApplication::translate("UpdateClient", "Cannot write %1: %2")
                                    .arg(destinationPath, transfer->file->errorString());
        abandon(transfer, FeedError::Invalid, message);
        return;
    }
    start(transfer, assetUrl(asset), MaximumRedirects);
}

void UpdateClient::cancel()
{
    if (activeReply_) {
        cancelled_ = true;
        activeReply_->abort();
    }
}

QUrl UpdateClient::assetUrl(const ReleaseAsset &asset) const
{
    // A private repository's files are only served through the API, with the
    // token; public files through their plain download URL.
    if (!config_.token.isEmpty() && asset.apiUrl.host() == config_.latestReleaseUrl.host()) {
        return asset.apiUrl;
    }
    return asset.downloadUrl;
}

void UpdateClient::start(Transfer *transfer, const QUrl &url, int redirectsLeft)
{
    if (!isAllowedUrl(url)) {
        abandon(transfer, FeedError::Invalid,
                QCoreApplication::translate("UpdateClient", "Refusing to download from an insecure address: %1")
                    .arg(url.toDisplayString()));
        return;
    }
#if QT_CONFIG(ssl)
    if (url.scheme() == QStringLiteral("https") && !QSslSocket::supportsSsl()) {
        abandon(transfer, FeedError::Network,
                QCoreApplication::translate("UpdateClient", "Secure connections are not available on this system."));
        return;
    }
#endif
    QNetworkRequest request(url);
    // Redirects are followed below so that the token never leaves its host.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(TransferTimeoutMilliseconds);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("KetupaView/%1").arg(QCoreApplication::applicationVersion()));
    request.setRawHeader("Accept", transfer->accept);
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    if (!config_.token.isEmpty() && url.host() == config_.latestReleaseUrl.host()) {
        request.setRawHeader("Authorization", "Bearer " + config_.token);
    }
    cancelled_ = false;
    QNetworkReply *reply = network_->get(request);
    activeReply_ = reply;
    activeTransfer_ = transfer;
    connect(reply, &QNetworkReply::readyRead, this, [this, transfer, reply] {
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            return;
        }
        const QByteArray chunk = reply->readAll();
        transfer->received += chunk.size();
        if (transfer->received > transfer->maximumBytes) {
            reply->abort();
            return;
        }
        if (transfer->file) {
            transfer->hash.addData(chunk);
            if (transfer->file->write(chunk) != chunk.size()) {
                reply->abort();
                return;
            }
            if (transfer->progress) {
                transfer->progress(transfer->received, transfer->expectedSize);
            }
        } else {
            transfer->body.append(chunk);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, transfer, reply, url, redirectsLeft] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!cancelled_ && isRedirect(status)) {
            const QUrl target =
                url.resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl());
            if (redirectsLeft > 0) {
                start(transfer, target, redirectsLeft - 1);
                return;
            }
        }
        finish(transfer, reply);
    });
}

void UpdateClient::abandon(Transfer *transfer, FeedError error, const QString &message)
{
    const std::unique_ptr<Transfer> owner(transfer);
    activeTransfer_ = nullptr;
    transfer->complete(*transfer, error, message);
}

void UpdateClient::finish(Transfer *transfer, QNetworkReply *reply)
{
    const std::unique_ptr<Transfer> owner(transfer);
    activeTransfer_ = nullptr;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (cancelled_) {
        cancelled_ = false;
        transfer->complete(*transfer, FeedError::Cancelled, QCoreApplication::translate("UpdateClient", "Cancelled."));
        return;
    }
    if (transfer->file && transfer->file->error() != QFileDevice::NoError) {
        transfer->complete(*transfer, FeedError::Invalid,
                           QCoreApplication::translate("UpdateClient", "Cannot write the download: %1")
                               .arg(transfer->file->errorString()));
        return;
    }
    if (transfer->received > transfer->maximumBytes) {
        transfer->complete(*transfer, FeedError::Invalid,
                           QCoreApplication::translate("UpdateClient", "The server sent more data than expected."));
        return;
    }
    if (status == 404) {
        transfer->complete(*transfer, FeedError::NotFound,
                           QCoreApplication::translate("UpdateClient", "No published release was found."));
        return;
    }
    if (reply->error() != QNetworkReply::NoError || status != 200) {
        const QString detail = reply->error() != QNetworkReply::NoError
                                   ? reply->errorString()
                                   : QCoreApplication::translate("UpdateClient", "HTTP status %1").arg(status);
        transfer->complete(*transfer, FeedError::Network, detail);
        return;
    }
    transfer->complete(*transfer, FeedError::None, {});
}

} // namespace ketupaview::update
