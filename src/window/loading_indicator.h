#pragma once

#include "theme/viewer_theme.h"

#include <QElapsedTimer>
#include <QWidget>

class QLabel;
class QTimer;

struct LoadingIndicatorTiming final {
    // Busy periods shorter than this never show the indicator.
    int showDelayMilliseconds = 1000;
    // Once shown, the indicator stays at least this long so it never blinks.
    int minimumVisibleMilliseconds = 400;
    // After this much busy time the title also shows the elapsed seconds.
    int elapsedTimeAfterMilliseconds = 5000;
};

// A toast-styled "still working" panel in the canvas's top-right corner. It
// appears only when a foreground load has been running for a while, and sits
// below the toast when both are visible. It is a status display, so it does
// not follow the notifications preference; it does use the toast opacity.
class LoadingIndicator final : public QWidget {
public:
    explicit LoadingIndicator(QWidget *canvas, QWidget *stackBelow = nullptr,
                              LoadingIndicatorTiming timing = {});

    void setOpacityPercent(int opacityPercent);
    void setTheme(const ketupaview::ui::themes::NotificationTheme &theme);
    // Starts (or continues) a busy period and updates the text.
    void setBusy(const QString &title, const QString &detail = {});
    void setIdle();

    [[nodiscard]] bool busy() const noexcept;
    [[nodiscard]] QString titleText() const;
    [[nodiscard]] QString detailText() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    class Spinner;

    void showNow();
    void hideNow();
    void updateTexts();
    void applyStyle();
    void positionIndicator();

    QWidget *canvas_ = nullptr;
    QWidget *stackBelow_ = nullptr;
    LoadingIndicatorTiming timing_;
    Spinner *spinner_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    QLabel *detailLabel_ = nullptr;
    QTimer *showTimer_ = nullptr;
    QTimer *hideTimer_ = nullptr;
    QTimer *elapsedTimer_ = nullptr;
    QElapsedTimer busyClock_;
    QElapsedTimer visibleClock_;
    QString title_;
    QString detail_;
    ketupaview::ui::themes::NotificationTheme theme_;
    int opacityPercent_ = 90;
    bool busy_ = false;
};
