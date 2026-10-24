#pragma once

#include "platform/os_integration/integration_manager.h"

#include <QWidget>

#include <array>

class QCheckBox;
class QLabel;

class OsIntegrationPage final : public QWidget {
    Q_OBJECT

public:
    explicit OsIntegrationPage(QWidget *parent = nullptr);

    [[nodiscard]] bool applyChanges();

private:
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
    std::array<bool, 4> touched_{};
    QVector<ketupaview::platform::IntegrationState> states_;
};
