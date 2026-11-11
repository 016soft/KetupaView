#pragma once

#include "theme/viewer_theme.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QString>

class QFont;
class QPainter;
class QRect;

namespace ketupaview::ui {

// The text boxes the image canvas draws over the image: the image (EXIF)
// information box and the warning message. It holds their content, position,
// opacity and theme; each setter returns whether anything visible changed,
// so the canvas repaints only then.
class CanvasOverlays final {
public:
    [[nodiscard]] bool setInformation(QString text, bool visible,
                                      ketupaview::ImageInformationPosition position,
                                      int backgroundOpacityPercent, int topInset);
    // Colors, corners, padding and margin of the information box.
    [[nodiscard]] bool setInformationTheme(const themes::OverlayBoxTheme &theme);
    [[nodiscard]] bool setWarningMessage(QString message);
    [[nodiscard]] const QString &warningMessage() const noexcept;
    [[nodiscard]] bool setAppearanceMode(ketupaview::AppearanceMode mode) noexcept;

    // The information box describes the shown image, so it is only painted
    // with one; the warning is painted in every state.
    void paintInformation(QPainter &painter, const QRect &canvasRect, const QFont &font) const;
    void paintWarning(QPainter &painter, const QRect &canvasRect, const QFont &font) const;

private:
    QString informationText_;
    bool informationVisible_ = false;
    ketupaview::ImageInformationPosition informationPosition_ =
        ketupaview::ImageInformationPosition::TopLeft;
    int informationOpacityPercent_ = 70;
    int informationTopInset_ = 0;
    themes::OverlayBoxTheme informationTheme_;
    QString warningMessage_;
    ketupaview::AppearanceMode appearanceMode_ = ketupaview::AppearanceMode::Dark;
};

} // namespace ketupaview::ui
