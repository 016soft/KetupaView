#pragma once

#include <QObject>
#include <QPointer>

#include <functional>

class QCheckBox;
class QPushButton;
class QSpinBox;
class QWidget;

// Access to the remembered reading positions, which live on disk. Both calls
// answer later, on the GUI thread, with a number of positions (counted, or
// removed). Empty functions disable the controls that need them.
struct RememberedPositionsAccess final {
    std::function<void(std::function<void(int)>)> count;
    std::function<void(std::function<void(int)>)> clear;
};

// The General page's controls for remembered reading positions, beside the
// "Remember the last image" check box: how long a position is kept, a button
// that forgets them all, and, when the user turns remembering off, an offer
// to forget the stored ones.
class RememberedPositionsControls final : public QObject {
    Q_OBJECT

public:
    RememberedPositionsControls(QCheckBox *rememberPositions, int expiryDays,
                                RememberedPositionsAccess access, QWidget *page);

    [[nodiscard]] QSpinBox *expiryDaysBox() const noexcept;
    [[nodiscard]] QPushButton *clearButton() const noexcept;
    [[nodiscard]] int expiryDays() const;
    void setExpiryDays(int days);

private:
    void offerToClear(bool turnedOff);

    QPointer<QWidget> page_;
    RememberedPositionsAccess access_;
    QSpinBox *expiryDays_ = nullptr;
    QPushButton *clear_ = nullptr;
};
