#pragma once

#include "theme/viewer_theme.h"
#include "video_transport_bar.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QPoint>
#include <QWidget>

#include <cstddef>
#include <functional>

class QLabel;
class QFrame;
class QGraphicsOpacityEffect;
class QHBoxLayout;
class QVBoxLayout;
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
    // The navigation controls' visibility, hide delay and opacity.
    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
    void setControlPreferences(bool showNavigationControls, int hideDelaySeconds,
                               int opacityPercent);
    void updatePointerPosition(const QPoint &canvasPosition);
    // Shows the video row (play/pause, seek bar, volume) above the controls.
    void setVideoMode(bool video);
    void updateVideoState(const ketupaview::ui::VideoPlaybackState &state);
    // Restyles and repositions the controls; behavior and state are kept.
    void setTheme(const ketupaview::ui::themes::MediaControlTheme &theme);
    [[nodiscard]] const ketupaview::ui::themes::MediaControlTheme &theme() const noexcept;
    // Window bars drawn over the canvas edges; themes keep the controls clear
    // of them unless they opt out.
    void setWindowBarInsets(int top, int bottom);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void positionControls();
    void raiseControls();
    void updateLockIcon(bool locked);
    void applyTheme();
    void placeScrubber(bool fullWidth);
    [[nodiscard]] int panelHeight() const;

    QWidget *canvas_ = nullptr;
    QSlider *scrubber_ = nullptr;
    QLabel *imageCounter_ = nullptr;
    QToolButton *lockButton_ = nullptr;
    QToolButton *openImageButton_ = nullptr;
    QToolButton *openFolderButton_ = nullptr;
    QToolButton *zoomInButton_ = nullptr;
    QToolButton *zoomOutButton_ = nullptr;
    QToolButton *rotateLeftButton_ = nullptr;
    QToolButton *rotateRightButton_ = nullptr;
    QToolButton *previousButton_ = nullptr;
    QToolButton *nextButton_ = nullptr;
    QFrame *leadingSeparator_ = nullptr;
    QFrame *trailingSeparator_ = nullptr;
    QVBoxLayout *outerLayout_ = nullptr;
    QHBoxLayout *mainRow_ = nullptr;
    QVBoxLayout *centerLayout_ = nullptr;
    QHBoxLayout *secondaryRow_ = nullptr;
    QHBoxLayout *openButtonRow_ = nullptr;
    QHBoxLayout *navigationButtonRow_ = nullptr;
    ketupaview::ui::themes::MediaControlTheme theme_;
    int windowBarTopInset_ = 0;
    int windowBarBottomInset_ = 0;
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
