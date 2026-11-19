#pragma once

#include <QObject>

#include <functional>

class QWidget;

namespace ketupaview::ui {

// Frees image memory while a window is minimized. When the window becomes
// minimized and `enabled` returns true, runs `release` and then returns the
// freed heap to the operating system; when it is restored after such a
// release, runs `restored` so the pages around the current one load again.
// `enabled` is asked at each minimize, so a changed preference applies at once.
//
// Only reported minimizes count: Wayland does not tell applications that
// their window was minimized, so there nothing is released.
class MinimizedMemoryRelease final : public QObject {
public:
    struct Callbacks final {
        std::function<bool()> enabled;
        std::function<void()> release;
        std::function<void()> restored;
    };

    MinimizedMemoryRelease(QWidget &window, Callbacks callbacks, QObject *parent = nullptr);

    [[nodiscard]] bool released() const noexcept { return released_; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void windowStateChanged();

    QWidget &window_;
    Callbacks callbacks_;
    bool released_ = false;
};

} // namespace ketupaview::ui
