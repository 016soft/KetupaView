#pragma once

#include "mpv_diagnostics.h"
#include "video_playback_state.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QColor>
#include <QMap>
#include <QOpenGLWidget>
#include <QSet>
#include <QSize>
#include <QString>
#include <QTemporaryDir>

#include <memory>
#include <optional>

struct mpv_handle;
struct mpv_render_context;
struct mpv_event_property;
class QKeyEvent;

namespace ketupaview::ui {

struct MpvMemoryStreams;

// One embedded mpv player drawn through libmpv's OpenGL render API, so Qt
// composites it like any other widget and KetupaView's overlays stay on top.
//
// The player loads the user's mpv configuration folder (mpv.conf, scripts,
// script-opts, ...) with input.conf filtered against KetupaView's shortcuts.
// A widget instance is tied to one configuration; the owner replaces the
// widget when the configuration changes.
//
// Mouse input follows the keyboard rule: inputs bound to a KetupaView mouse
// action are ignored here so they propagate to the image canvas below;
// everything else, and the pointer position for mpv's on-screen controller,
// goes to mpv.
class MpvVideoWidget final : public QOpenGLWidget {
    Q_OBJECT

public:
    struct Configuration final {
        QString configDirectory;
        // Canonical mpv key names (see mpv_input_filter.h).
        QSet<QString> reservedKeys;
        QMap<int, ketupaview::MouseAction> mouseActions;
        // Decoder threads forced after mpv.conf is read; 0 leaves them to mpv.
        int decoderThreads = 0;
    };

    explicit MpvVideoWidget(Configuration configuration, QWidget *parent = nullptr);
    ~MpvVideoWidget() override;

    // False when mpv could not be created; initializationError() says why.
    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] QString initializationError() const;
    [[nodiscard]] const Configuration &configuration() const noexcept;
    // input.conf keys whose bindings were removed for KetupaView shortcuts.
    [[nodiscard]] QStringList filteredInputKeys() const;

    void playFile(const QString &path);
    // Plays an archive member that the loader has read into memory.
    void playMemory(QByteArray data, const QString &displayName);
    void stop();
    // Letterbox color around the video; KetupaView keeps it equal to the
    // image canvas background, whatever the mpv configuration says.
    void setBackgroundColor(const QColor &color);
    // Sends a key press KetupaView did not use to mpv; false if not sent.
    bool forwardKeyPress(const QKeyEvent &event);
    // An mpv property as text ("" when unavailable), for status and checks.
    [[nodiscard]] QString propertyString(const char *name) const;
    // Runs an mpv command asynchronously, so slow files never block the GUI.
    void command(std::initializer_list<const char *> arguments);
    // Displayed size (after aspect and rotation); empty before a frame.
    [[nodiscard]] QSize videoSize() const noexcept;
    [[nodiscard]] VideoPlaybackState playbackState() const noexcept;

signals:
    void playbackFailed(const QString &message);
    // mpv ran "quit" (for example its default `q` binding). The core is gone;
    // the owner discards this widget and creates a new one for the next video.
    void playerShutDown();
    void videoSizeChanged(const QSize &size);
    void playbackStateChanged(const ketupaview::ui::VideoPlaybackState &state);

protected:
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    // A translated explanation for an mpv error code.
    [[nodiscard]] static QString playbackErrorText(int error);
    [[nodiscard]] bool createPlayer();
    void destroyRenderContext();
    void loadPending();
    void processEvents();
    void handlePropertyChange(const mpv_event_property &property);
    [[nodiscard]] bool ketupaViewOwnsMouseInput(int input) const;
    [[nodiscard]] static const char *mpvButtonName(Qt::MouseButton button);

    Configuration configuration_;
    QString initializationError_;
    QStringList filteredInputKeys_;
    // Holds the filtered input.conf for the lifetime of the player.
    QTemporaryDir inputConfDirectory_;
    std::shared_ptr<MpvMemoryStreams> memoryStreams_;
    mpv_handle *mpv_ = nullptr;
    mpv_render_context *renderContext_ = nullptr;
    // A load requested before the GL render context exists.
    std::optional<QString> pendingUrl_;
    QSize videoSize_{0, 0};
    QColor backgroundColor_{Qt::black};
    VideoPlaybackState playbackState_;
    // Buttons whose press went to mpv, so their release goes there too.
    Qt::MouseButtons forwardedButtons_;
    MpvLogForwarder logForwarder_;
    // The first render after each load is logged.
    bool firstFrameLogged_ = true;
};

} // namespace ketupaview::ui
