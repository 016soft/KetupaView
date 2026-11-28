#pragma once

#include "platform/os_integration/integration_manager.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

#include <array>

class QCheckBox;
class QComboBox;
class QLabel;

// Preferences → OS Integration: file associations and context menus, which
// apply to the OS directly (applyChanges), and on Linux the file picker the
// Open commands use, which is a stored preference (setPreferences/applyTo).
class OsIntegrationPage final : public QWidget {
    Q_OBJECT

public:
    explicit OsIntegrationPage(const ketupaview::ViewerPreferences &preferences,
                               QWidget *parent = nullptr);

    [[nodiscard]] bool applyChanges();
    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void addFilePickerGroup(QLayout *layout);
    void refreshStates();
    void updateRow(ketupaview::platform::IntegrationFeature feature,
                   QCheckBox *checkBox, QLabel *statusLabel);

    ketupaview::platform::IntegrationManager manager_;
    QCheckBox *association_ = nullptr;
    QCheckBox *imageAndCbz_ = nullptr;
    QCheckBox *zipAnd7z_ = nullptr;
    QCheckBox *folders_ = nullptr;
    QLabel *associationStatus_ = nullptr;
    QLabel *imageAndCbzStatus_ = nullptr;
    QLabel *zipAnd7zStatus_ = nullptr;
    QLabel *foldersStatus_ = nullptr;
    QLabel *errorStatus_ = nullptr;
    // Linux only; null elsewhere, where the preference is left unchanged.
    QComboBox *filePicker_ = nullptr;
    std::array<bool, 4> touched_{};
    QVector<ketupaview::platform::IntegrationState> states_;
};
