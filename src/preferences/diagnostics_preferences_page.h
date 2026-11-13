#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

// Preferences → Diagnostics: the application log (KetupaView.log beside the
// settings file) — whether it is written, its level, the size at which it is
// rotated and how many older logs are kept — and the opt-in performance
// diagnostics, whose reports go to the "diagnostics" folder beside the same
// settings file. Changes apply when the dialog is accepted, without restarting.
class DiagnosticsPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    // `logFilePath` is shown and its folder can be opened; the performance
    // report folder beside it likewise. Empty hides both locations.
    DiagnosticsPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                               QString logFilePath, QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void updateState();
    static void openFolder(const QString &folder);

    QString logFilePath_;
    QString reportDirectory_;
    QCheckBox *enabled_ = nullptr;
    QComboBox *level_ = nullptr;
    QSpinBox *maxFileSizeMiB_ = nullptr;
    QSpinBox *backupCount_ = nullptr;
    QLabel *location_ = nullptr;
    QPushButton *openFolder_ = nullptr;
    QCheckBox *performanceDiagnostics_ = nullptr;
    QLabel *reportLocation_ = nullptr;
    QPushButton *openReportFolder_ = nullptr;
};
