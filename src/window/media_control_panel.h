#pragma once

#include "video_transport_bar.h"

#include <QPoint>
#include <QWidget>

#include <cstddef>
#include <functional>

class QLabel;
class QGraphicsOpacityEffect;
class QSlider;
class QTimer;
class QToolButton;

class MediaControlPanel final : public QWidget {
    Q_OBJECT

public:
    struct Callbacks final {
        std::function<void()> openImage;
        std::function<void()> openFolder;
        std::function<void(bool)> navigatePage;
        std::function<void(bool)> rotate;
        std::function<void(bool)> zoom;
        std::function<void(std::size_t)> seek;
        VideoTransportBar::Callbacks video;
    };

    explicit MediaControlPanel(QWidget *canvas, Callbacks callbacks);

    void updateSequenceState(std::size_t imageCount, std::size_t currentIndex,
                             bool hasCurrentImage);
    void retranslate();
    void setControlPreferences(bool showNavigationControls, int hideDelaySeconds,
                               int opacityPercent);
    void updatePointerPosition(const QPoint &canvasPosition);
    // Shows the video row (play/pause, seek bar, volume) above the controls.
    void setVideoMode(bool video);
    void updateVideoState(const ketupaview::ui::VideoPlaybackState &state);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void positionControls();
    void raiseControls();
    void updateLockIcon(bool locked);

    QWidget *canvas_ = nullptr;
    QSlider *scrubber_ = nullptr;
    QLabel *imageCounter_ = nullptr;
    QToolButton *lockButton_ = nullptr;
    VideoTransportBar *videoBar_ = nullptr;
    QTimer *hideTimer_ = nullptr;
    QGraphicsOpacityEffect *navigationOpacityEffect_ = nullptr;
    Callbacks callbacks_;
    std::size_t imageCount_ = 0;
    std::size_t currentIndex_ = 0;
    bool hasCurrentImage_ = false;
    bool showNavigationControls_ = true;
    int hideDelayMilliseconds_ = 3000;
    int opacityPercent_ = 90;
};
