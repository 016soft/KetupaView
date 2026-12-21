#pragma once

#include "platform/os_integration/integration_manager.h"
#include "platform/os_integration/integration_task_runner.h"

#include "core/viewer_preferences.h"

#include <QWidget>

#include <array>

class QCheckBox;
class QComboBox;
class QLabel;

// Preferences → OS Integration: file associations and context menus, which
// apply to the OS directly (startApplyingChanges), and on Linux the file
// picker the Open commands use, which is a stored preference
// (setPreferences/applyTo).
//
// Reading and changing the OS state runs on a worker thread
// (IntegrationTaskRunner): the page opens at once and shows a busy note with
// its integration rows disabled while an operation runs.
class OsIntegrationPage final : public QWidget {
    Q_OBJECT

public:
    // `integrationOptions` empty: the live platform locations (tests inject
    // temporary ones).
    explicit OsIntegrationPage(const ketupaview::ViewerPreferences &preferences,
                               QWidget *parent = nullptr,
                               ketupaview::platform::IntegrationOptions integrationOptions = {});

    // True while the state is read or changes are applied.
    [[nodiscard]] bool isBusy() const noexcept { return runner_.isBusy(); }
    // True while changes are applied: the dialog must not close then.
    [[nodiscard]] bool isApplying() const noexcept { return applying_; }
    // Rows the user toggled since the last successful apply.
    [[nodiscard]] bool hasPendingChanges() const;
    // Starts applying the toggled rows; changesApplied() or needsAttention()
    // follows. Returns false, without starting, while busy or when nothing
    // was toggled.
    bool startApplyingChanges();
    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

signals:
    // All changes were applied.
    void changesApplied();
    // Some changes failed (the page shows why), or an apply is still
    // running after a moment: the page should be shown.
    void needsAttention();
    void applyingChanged(bool applying);

private:
    void addFilePickerGroup(QLayout *layout);
    void setBusy(const QString &activity);
    void showStates(const QVector<ketupaview::platform::IntegrationState> &states);
    void finishApplying(const QVector<ketupaview::platform::IntegrationResult> &results,
                        const QVector<ketupaview::platform::IntegrationState> &states,
                        const QString &desktopFileId);
    void updateRow(ketupaview::platform::IntegrationFeature feature,
                   QCheckBox *checkBox, QLabel *statusLabel);

    ketupaview::platform::IntegrationTaskRunner runner_;
    QCheckBox *association_ = nullptr;
    QCheckBox *imageAndCbz_ = nullptr;
    QCheckBox *zipAnd7z_ = nullptr;
    QCheckBox *folders_ = nullptr;
    QLabel *associationStatus_ = nullptr;
    QLabel *imageAndCbzStatus_ = nullptr;
    QLabel *zipAnd7zStatus_ = nullptr;
    QLabel *foldersStatus_ = nullptr;
    QLabel *errorStatus_ = nullptr;
    QLabel *activityStatus_ = nullptr;
    // Linux only; null elsewhere, where the preference is left unchanged.
    QComboBox *filePicker_ = nullptr;
    std::array<bool, 4> touched_{};
    bool applying_ = false;
    QVector<ketupaview::platform::IntegrationState> states_;
};
