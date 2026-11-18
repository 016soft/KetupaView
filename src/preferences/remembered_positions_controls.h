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
// "Remember the last image" check box: how many are kept, a button
// that forgets them all, and, when the user turns remembering off, an offer
// to forget the stored ones.
class RememberedPositionsControls final : public QObject {
    Q_OBJECT

public:
    RememberedPositionsControls(QCheckBox *rememberPositions, int limit,
                                RememberedPositionsAccess access, QWidget *page);

    [[nodiscard]] QSpinBox *limitBox() const noexcept;
    [[nodiscard]] QPushButton *clearButton() const noexcept;
    // Negative: unlimited.
    [[nodiscard]] int limit() const;
    void setLimit(int limit);

private:
    void offerToClear(bool turnedOff);

    QPointer<QWidget> page_;
    RememberedPositionsAccess access_;
    QSpinBox *limit_ = nullptr;
    QPushButton *clear_ = nullptr;
};
