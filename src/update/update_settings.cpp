#include "update_settings.h"

#include <QSettings>

#include <memory>

namespace ketupaview::update {
namespace {

const QString AutomaticChecksKey = QStringLiteral("updates/checkAutomatically");
const QString LastCheckKey = QStringLiteral("updates/lastCheck");
const QString SkippedVersionKey = QStringLiteral("updates/skippedVersion");
const QString PendingGroup = QStringLiteral("updates/pending");

std::unique_ptr<QSettings> openSettings(const QString &path)
{
    if (!path.isEmpty()) {
        return std::make_unique<QSettings>(path, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope,
                                       QStringLiteral("KetupaView"), QStringLiteral("KetupaView"));
}

} // namespace

UpdateSettings::UpdateSettings(QString settingsFilePath)
    : settingsFilePath_(std::move(settingsFilePath))
{
}

bool UpdateSettings::automaticChecks() const
{
    return openSettings(settingsFilePath_)->value(AutomaticChecksKey, true).toBool();
}

void UpdateSettings::setAutomaticChecks(bool enabled)
{
    openSettings(settingsFilePath_)->setValue(AutomaticChecksKey, enabled);
}

QDateTime UpdateSettings::lastCheck() const
{
    return openSettings(settingsFilePath_)->value(LastCheckKey).toDateTime();
}

void UpdateSettings::setLastCheck(const QDateTime &time)
{
    openSettings(settingsFilePath_)->setValue(LastCheckKey, time.toUTC());
}

QString UpdateSettings::skippedVersion() const
{
    return openSettings(settingsFilePath_)->value(SkippedVersionKey).toString();
}

void UpdateSettings::setSkippedVersion(const QString &version)
{
    openSettings(settingsFilePath_)->setValue(SkippedVersionKey, version);
}

std::optional<PendingUpdate> UpdateSettings::pendingUpdate() const
{
    const auto settings = openSettings(settingsFilePath_);
    settings->beginGroup(PendingGroup);
    PendingUpdate pending{settings->value(QStringLiteral("fromVersion")).toString(),
                          settings->value(QStringLiteral("toVersion")).toString(),
                          settings->value(QStringLiteral("packagePath")).toString(),
                          settings->value(QStringLiteral("logPath")).toString(),
                          settings->value(QStringLiteral("startedAt")).toDateTime()};
    if (pending.fromVersion.isEmpty() || pending.toVersion.isEmpty()) {
        return std::nullopt;
    }
    return pending;
}

void UpdateSettings::setPendingUpdate(const PendingUpdate &pending)
{
    const auto settings = openSettings(settingsFilePath_);
    settings->beginGroup(PendingGroup);
    settings->setValue(QStringLiteral("fromVersion"), pending.fromVersion);
    settings->setValue(QStringLiteral("toVersion"), pending.toVersion);
    settings->setValue(QStringLiteral("packagePath"), pending.packagePath);
    settings->setValue(QStringLiteral("logPath"), pending.logPath);
    settings->setValue(QStringLiteral("startedAt"), pending.startedAt.toUTC());
    settings->endGroup();
    // Written right before the process exits: make sure it is on disk.
    settings->sync();
}

void UpdateSettings::clearPendingUpdate()
{
    openSettings(settingsFilePath_)->remove(PendingGroup);
}

} // namespace ketupaview::update
