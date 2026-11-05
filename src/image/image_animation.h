#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QString>

#include <functional>

class QBuffer;
class QMovie;
#ifdef KETUPAVIEW_HAS_WEBP
class QTimer;
struct WebPAnimDecoder;
#endif

// Timer interval for an animation frame of the given duration.
[[nodiscard]] int animationFrameDelayMilliseconds(int frameDurationMilliseconds) noexcept;

class ImageAnimationPlayer final : public QObject {
public:
    explicit ImageAnimationPlayer(QObject *parent = nullptr);
    ~ImageAnimationPlayer() override;

    void setFrameHandler(std::function<void(QImage)> handler);
    [[nodiscard]] bool startFromFile(const QString &filePath, const QByteArray &format);
    [[nodiscard]] bool startFromData(QByteArray imageData, const QByteArray &format);
#ifdef KETUPAVIEW_HAS_WEBP
    [[nodiscard]] bool startWebP(QByteArray imageData);
#endif
    void stop();
    [[nodiscard]] bool isPlaying() const noexcept;

private:
    [[nodiscard]] bool startMovie(QMovie *movie, QBuffer *buffer);
#ifdef KETUPAVIEW_HAS_WEBP
    [[nodiscard]] bool advanceWebPFrame();
#endif

    QMovie *movie_ = nullptr;
    QBuffer *movieBuffer_ = nullptr;
#ifdef KETUPAVIEW_HAS_WEBP
    QByteArray webpAnimationData_;
    WebPAnimDecoder *webpAnimationDecoder_ = nullptr;
    QTimer *webpAnimationTimer_ = nullptr;
    int webpAnimationLoopCount_ = 0;
    int webpAnimationLoopsCompleted_ = 0;
    int webpAnimationPreviousTimestamp_ = 0;
    int webpAnimationCanvasWidth_ = 0;
    int webpAnimationCanvasHeight_ = 0;
#endif
    std::function<void(QImage)> frameHandler_;
};
