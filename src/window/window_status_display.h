#pragma once

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include "theme/viewer_theme.h"

#include <optional>

#include <QObject>
#include <QSize>
#include <QString>

class ImageCanvas;
class QLabel;
class QMainWindow;
class QMenuBar;

class WindowStatusDisplay final : public QObject {
public:
    WindowStatusDisplay(QMainWindow *window, ImageCanvas *canvas, QMenuBar *menuBar);

    [[nodiscard]] QLabel *compactCounter() const noexcept;
    void update(const ketupaview::ViewerPreferences &preferences,
                const ketupaview::ImageSequence &sequence, const QString &currentPath,
                const QString &currentEntryPath, const QString &imageFormat,
                int imageInformationTopInset);
    void updateCompactCounter(const ketupaview::ViewerPreferences &preferences,
                              const ketupaview::ImageSequence &sequence);
    void updateImageInformation(const ketupaview::ViewerPreferences &preferences,
                                 const ketupaview::ImageSequence &sequence,
                                 const QString &currentPath, const QString &currentEntryPath,
                                 const QString &imageFormat, int imageInformationTopInset);
    void positionCompactCounter(ketupaview::CompactCounterPosition position);
    // Look of the compact counter and the information box on the canvas.
    void setTheme(const ketupaview::ui::themes::ViewerTheme &theme);
    // While a video plays the canvas holds only a placeholder, so the status
    // shows the video's size (when known) and no zoom; nullopt for images.
    void setVideoSize(std::optional<QSize> size);

private:
    void updateStatusBar(const ketupaview::ViewerPreferences &preferences,
                         const ketupaview::ImageSequence &sequence);

    QMainWindow *window_ = nullptr;
    ImageCanvas *canvas_ = nullptr;
    QMenuBar *menuBar_ = nullptr;
    QLabel *compactCounter_ = nullptr;
    std::optional<QSize> videoSize_;
    ketupaview::ui::themes::OverlayBoxTheme counterTheme_;
    // The counter style sheet is rebuilt only when one of its inputs changes.
    QString compactCounterStyleSheet_;
};
