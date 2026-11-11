#pragma once

#include "loading_indicator_clock.h"
#include "theme/viewer_theme.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

#include <memory>

class QLabel;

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
    // Without a clock the indicator uses the real one (QtLoadingIndicatorClock).
    explicit LoadingIndicator(QWidget *canvas, QWidget *stackBelow = nullptr,
                              LoadingIndicatorTiming timing = {},
                              std::unique_ptr<LoadingIndicatorClock> clock = nullptr);
    ~LoadingIndicator() override;

    void setOpacityPercent(int opacityPercent);
    // A status display rather than a notification: it ignores the
    // notifications switch but matches the toast's opacity.
    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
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
    void scheduleRefresh();
    [[nodiscard]] qint64 busyMilliseconds() const;

    QWidget *canvas_ = nullptr;
    QWidget *stackBelow_ = nullptr;
    LoadingIndicatorTiming timing_;
    Spinner *spinner_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    QLabel *detailLabel_ = nullptr;
    std::unique_ptr<LoadingIndicatorClock> clock_;
    qint64 busySince_ = -1;
    qint64 visibleSince_ = -1;
    QString title_;
    QString detail_;
    ketupaview::ui::themes::NotificationTheme theme_;
    int opacityPercent_ = 90;
    bool busy_ = false;
};
