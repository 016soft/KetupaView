// UpdateClient against small local HTTP servers: the release feed, redirects
// to another host (where the token must not be sent), checksum and size
// checks; and, on Linux, the verified replacement of an AppImage file.

#include "update/package_installer.h"
#include "update/update_client.h"
#include "update_test_server.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

using namespace ketupaview::update;

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

QString sha256(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QByteArray releaseJson(const QString &apiBase, const QString &downloadBase, qint64 size)
{
    return QStringLiteral(R"({"tag_name": "v9.0.0", "draft": false, "prerelease": false,
        "html_url": "https://example.invalid/r", "body": "Notes",
        "assets": [{"name": "KetupaView-9.0.0-Linux-x86_64.AppImage", "size": %3,
                    "url": "%1/api/asset", "browser_download_url": "%2/public/asset"}]})")
        .arg(apiBase, downloadBase)
        .arg(size)
        .toUtf8();
}

bool testFeedAndDownloads(const QString &directory)
{
    bool ok = true;
    FakeServer api(QHostAddress(QStringLiteral("127.0.0.1")));
    // Another loopback address is another host, like GitHub's file server.
    FakeServer files(QHostAddress(QStringLiteral("127.0.0.2")));
    if (!check(api.listening && files.listening, "local test servers listen")) {
        return false;
    }
    const QByteArray payload(300000, 'k');
    api.routes.insert("/latest", {200, releaseJson(api.base(), files.base(), payload.size()), {}});
    api.routes.insert("/api/asset", {302, {}, (files.base() + QStringLiteral("/blob")).toUtf8()});
    files.routes.insert("/blob", {200, payload, {}});
    files.routes.insert("/public/asset", {200, payload, {}});
    files.routes.insert("/short", {200, payload.left(100), {}});
    files.routes.insert("/insecure", {302, {}, "http://example.com/x"});

    UpdateFeedConfig config{QUrl(api.base() + QStringLiteral("/latest")), "secret-token"};
    UpdateClient client(config);

    std::optional<ReleaseInfo> release;
    waitFor([&](auto done) {
        client.fetchLatestRelease([&, done](std::optional<ReleaseInfo> result, FeedError, QString) {
            release = std::move(result);
            done();
        });
    });
    ok &= check(release && release->version == Version{9, 0, 0}, "release feed is read");
    ok &= check(api.authorization.value("/latest") == "Bearer secret-token",
                "token is sent to the feed host");
    if (!release) {
        return false;
    }

    const QString target = QDir(directory).filePath(QStringLiteral("download.bin"));
    FeedError error = FeedError::Invalid;
    qint64 lastProgress = 0;
    waitFor([&](auto done) {
        client.download(release->assets.front(), target, sha256(payload),
                        [&](qint64 received, qint64) { lastProgress = received; },
                        [&, done](FeedError result, QString) {
                            error = result;
                            done();
                        });
    });
    QFile downloaded(target);
    ok &= check(error == FeedError::None && downloaded.open(QIODevice::ReadOnly) &&
                    downloaded.readAll() == payload,
                "token download follows the API redirect");
    downloaded.close();
    ok &= check(lastProgress == payload.size(), "progress reaches the full size");
    ok &= check(files.authorization.contains("/blob") && files.authorization.value("/blob").isEmpty(),
                "token is not sent to the redirect host");

    UpdateClient anonymous(UpdateFeedConfig{config.latestReleaseUrl, {}});
    error = FeedError::Invalid;
    waitFor([&](auto done) {
        anonymous.download(release->assets.front(), target, QString(64, QLatin1Char('0')), {},
                           [&, done](FeedError result, QString) {
                               error = result;
                               done();
                           });
    });
    ok &= check(files.authorization.contains("/public/asset"),
                "without a token the public download URL is used");
    ok &= check(error == FeedError::Invalid && !QFile::exists(target),
                "checksum mismatch fails and removes the file");

    ReleaseAsset shortAsset = release->assets.front();
    shortAsset.downloadUrl = QUrl(files.base() + QStringLiteral("/short"));
    error = FeedError::None;
    waitFor([&](auto done) {
        anonymous.download(shortAsset, target, sha256(payload), {}, [&, done](FeedError result, QString) {
            error = result;
            done();
        });
    });
    ok &= check(error == FeedError::Invalid && !QFile::exists(target), "short download is refused");

    ReleaseAsset smallAsset = release->assets.front();
    smallAsset.size = 1000;
    error = FeedError::None;
    waitFor([&](auto done) {
        anonymous.download(smallAsset, target, sha256(payload), {}, [&, done](FeedError result, QString) {
            error = result;
            done();
        });
    });
    ok &= check(error == FeedError::Invalid && !QFile::exists(target),
                "more data than the release lists is refused");

    ReleaseAsset insecure = release->assets.front();
    insecure.downloadUrl = QUrl(files.base() + QStringLiteral("/insecure"));
    error = FeedError::None;
    waitFor([&](auto done) {
        anonymous.download(insecure, target, sha256(payload), {}, [&, done](FeedError result, QString) {
            error = result;
            done();
        });
    });
    ok &= check(error == FeedError::Invalid, "redirect to plain http on the internet is refused");

    UpdateClient missing(UpdateFeedConfig{QUrl(api.base() + QStringLiteral("/private")), {}});
    FeedError feedError = FeedError::None;
    waitFor([&](auto done) {
        missing.fetchLatestRelease([&, done](std::optional<ReleaseInfo>, FeedError result, QString) {
            feedError = result;
            done();
        });
    });
    ok &= check(feedError == FeedError::NotFound, "404 (private or no release) is NotFound");
    ok &= check(!UpdateClient::isAllowedUrl(QUrl(QStringLiteral("http://example.com/x"))) &&
                    UpdateClient::isAllowedUrl(QUrl(QStringLiteral("https://example.com/x"))),
                "https everywhere, http only on loopback");
    return ok;
}

#if defined(Q_OS_LINUX)
bool writeScript(const QString &path, const QByteArray &versionLine)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write("#!/bin/sh\necho '" + versionLine + "'\n") > 0;
}

bool testAppImageReplacement(const QString &directory)
{
    bool ok = true;
    const QString target = QDir(directory).filePath(QStringLiteral("KetupaView.AppImage"));
    const QString staged = QDir(directory).filePath(QStringLiteral(".staged.part"));
    QFile old(target);
    (void)old.open(QIODevice::WriteOnly);
    old.write("old");
    old.close();

    writeScript(staged, "KetupaView 9.0.1");
    QString error;
    QObject context;
    waitFor([&](auto done) {
        verifyAndReplaceAppImage(staged, target, Version{9, 0, 0}, &context,
                                 [&, done](QString result) {
                                     error = result;
                                     done();
                                 });
    });
    (void)old.open(QIODevice::ReadOnly);
    ok &= check(!error.isEmpty() && old.readAll() == "old" && !QFile::exists(staged),
                "a new file reporting another version is refused; the old one is kept");
    old.close();

    writeScript(staged, "KetupaView 9.0.0");
    error = QStringLiteral("not run");
    waitFor([&](auto done) {
        verifyAndReplaceAppImage(staged, target, Version{9, 0, 0}, &context,
                                 [&, done](QString result) {
                                     error = result;
                                     done();
                                 });
    });
    (void)old.open(QIODevice::ReadOnly);
    ok &= check(error.isEmpty() && old.readAll().contains("KetupaView 9.0.0") &&
                    !QFile::exists(staged) && (QFile::permissions(target) & QFile::ExeOwner),
                "a verified new AppImage replaces the old file");
    return ok;
}
#endif

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QTemporaryDir directory;
    bool ok = directory.isValid();
    ok &= testFeedAndDownloads(directory.path());
#if defined(Q_OS_LINUX)
    ok &= testAppImageReplacement(directory.path());
#endif
    return ok ? 0 : 1;
}
