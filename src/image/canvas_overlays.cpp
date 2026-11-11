#include "canvas_overlays.h"

#include "image_information_overlay.h"
#include "image_warning_overlay.h"

#include <QFont>
#include <QPainter>
#include <QRect>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {

bool CanvasOverlays::setInformation(QString text, bool visible,
                                    ketupaview::ImageInformationPosition position,
                                    int backgroundOpacityPercent, int topInset)
{
    backgroundOpacityPercent = std::clamp(backgroundOpacityPercent, 0, 100);
    topInset = std::max(0, topInset);
    if (informationText_ == text && informationVisible_ == visible &&
        informationPosition_ == position &&
        informationOpacityPercent_ == backgroundOpacityPercent &&
        informationTopInset_ == topInset) {
        return false;
    }
    informationText_ = std::move(text);
    informationVisible_ = visible;
    informationPosition_ = position;
    informationOpacityPercent_ = backgroundOpacityPercent;
    informationTopInset_ = topInset;
    return true;
}

bool CanvasOverlays::setInformationTheme(const themes::OverlayBoxTheme &theme)
{
    if (theme == informationTheme_) {
        return false;
    }
    informationTheme_ = theme;
    // A hidden box looks the same with any theme.
    return informationVisible_;
}

bool CanvasOverlays::setWarningMessage(QString message)
{
    if (warningMessage_ == message) {
        return false;
    }
    warningMessage_ = std::move(message);
    return true;
}

const QString &CanvasOverlays::warningMessage() const noexcept
{
    return warningMessage_;
}

bool CanvasOverlays::setAppearanceMode(ketupaview::AppearanceMode mode) noexcept
{
    if (appearanceMode_ == mode) {
        return false;
    }
    appearanceMode_ = mode;
    return true;
}

void CanvasOverlays::paintInformation(QPainter &painter, const QRect &canvasRect,
                                      const QFont &font) const
{
    if (!informationVisible_) {
        return;
    }
    detail::paintImageInformationOverlay(painter, canvasRect, font, informationText_,
                                         informationPosition_, informationOpacityPercent_,
                                         informationTopInset_, appearanceMode_,
                                         informationTheme_);
}

void CanvasOverlays::paintWarning(QPainter &painter, const QRect &canvasRect,
                                  const QFont &font) const
{
    detail::paintImageWarningOverlay(painter, canvasRect, font, warningMessage_,
                                     appearanceMode_);
}

} // namespace ketupaview::ui
