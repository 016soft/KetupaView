// Entry point of the video module (ketupaview_video): adapts QtVideoPlayer's
// Qt signals to the plain VideoPlayer interface the application loads.
#include "qt_video_player.h"
#include "video_player.h"

#include <QtGlobal>

#include <memory>

namespace ketupaview::ui {
namespace {

class QtMultimediaVideoPlayer final : public VideoPlayer {
public:
    explicit QtMultimediaVideoPlayer(const VideoPlayerCallbacks &callbacks)
        : player_(std::make_unique<QtVideoPlayer>())
    {
        // The player owns these connections; they end when it is destroyed.
        QObject::connect(player_.get(), &QtVideoPlayer::frameReady, player_.get(),
                         [callback = callbacks.frameReady](const QImage &frame) {
                             if (callback) callback(frame);
                         });
        QObject::connect(player_.get(), &QtVideoPlayer::playbackFailed, player_.get(),
                         [callback = callbacks.playbackFailed](const QString &message) {
                             if (callback) callback(message);
                         });
        QObject::connect(player_.get(), &QtVideoPlayer::videoSizeChanged, player_.get(),
                         [callback = callbacks.videoSizeChanged](const QSize &size) {
                             if (callback) callback(size);
                         });
        QObject::connect(player_.get(), &QtVideoPlayer::playbackStateChanged, player_.get(),
                         [callback = callbacks.playbackStateChanged](const VideoPlaybackState &state) {
                             if (callback) callback(state);
                         });
    }

    void playFile(const QString &path) override { player_->playFile(path); }
    void playMemory(QByteArray data, const QString &displayName) override
    {
        player_->playMemory(std::move(data), displayName);
    }
    void stop() override { player_->stop(); }
    void togglePause() override { player_->togglePause(); }
    void seek(double seconds) override { player_->seek(seconds); }
    void setVolume(int percent) override { player_->setVolume(percent); }
    void toggleMute() override { player_->toggleMute(); }
    [[nodiscard]] QSize videoSize() const override { return player_->videoSize(); }

private:
    std::unique_ptr<QtVideoPlayer> player_;
};

} // namespace
} // namespace ketupaview::ui

extern "C" Q_DECL_EXPORT ketupaview::ui::VideoPlayer *
ketupaview_create_video_player(int interfaceVersion,
                               const ketupaview::ui::VideoPlayerCallbacks *callbacks)
{
    if (interfaceVersion != ketupaview::ui::VideoPlayerInterfaceVersion || callbacks == nullptr) {
        return nullptr;
    }
    return new ketupaview::ui::QtMultimediaVideoPlayer(*callbacks);
}
