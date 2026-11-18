#pragma once

// The updater's own entries in the settings file ("updates/..."): whether to
// check automatically, when the last check ran, a version the user chose to
// skip, and the record of an update that was started but whose result is
// only known after the next start.

#include <QDateTime>
#include <QString>

#include <optional>

namespace ketupaview::update {

// Written just before KetupaView exits to apply an update. The next start
// compares its own version with these to tell the user whether it worked.
struct PendingUpdate final {
    QString fromVersion;
    QString toVersion;
    QString packagePath;  // the downloaded installer (Windows)
    QString logPath;      // the installer's log (Windows)
    QDateTime startedAt;
};

class UpdateSettings final {
public:
    explicit UpdateSettings(QString settingsFilePath);

    [[nodiscard]] bool automaticChecks() const;
    void setAutomaticChecks(bool enabled);
    [[nodiscard]] QDateTime lastCheck() const;
    void setLastCheck(const QDateTime &time);
    [[nodiscard]] QString skippedVersion() const;
    void setSkippedVersion(const QString &version);

    [[nodiscard]] std::optional<PendingUpdate> pendingUpdate() const;
    void setPendingUpdate(const PendingUpdate &pending);
    void clearPendingUpdate();

private:
    QString settingsFilePath_;
};

} // namespace ketupaview::update
