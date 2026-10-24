#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QToolButton>

class QEnterEvent;
class QEvent;
class QPaintEvent;

namespace ketupaview::ui {

enum class TitleBarGlyph {
    Close,
    Fullscreen,
    Maximize,
    Minimize,
    Restore,
};

class TitleBarButton final : public QToolButton {
public:
    explicit TitleBarButton(TitleBarGlyph glyph, AppearanceMode appearanceMode,
                            QWidget *parent = nullptr);

    void setGlyph(TitleBarGlyph glyph);
    void setAppearanceMode(AppearanceMode appearanceMode);
    [[nodiscard]] TitleBarGlyph glyph() const noexcept;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    TitleBarGlyph glyph_;
    AppearanceMode appearanceMode_;
    bool hovered_ = false;
};

} // namespace ketupaview::ui
