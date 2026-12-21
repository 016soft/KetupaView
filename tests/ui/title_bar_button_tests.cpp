#include "theme/application_theme.h"
#include "window/title_bar_button.h"

#include <QApplication>
#include <QCoreApplication>
#include <QEnterEvent>
#include <QImage>
#include <QPainter>
#include <QtMath>

#include <algorithm>
#include <array>
#include <iostream>
#include <unordered_map>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

QImage renderButton(ketupaview::ui::TitleBarButton &button, qreal devicePixelRatio = 1.0)
{
    const QSize logicalSize = button.size();
    const QSize pixelSize(qRound(logicalSize.width() * devicePixelRatio),
                          qRound(logicalSize.height() * devicePixelRatio));
    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(devicePixelRatio);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    button.render(&painter);
    return image;
}

bool hasContrastingStroke(const QImage &image, bool lightGlyph)
{
    const QImage normalized = image.convertToFormat(QImage::Format_ARGB32);
    std::unordered_map<QRgb, int> colorCounts;
    for (int y = 0; y < normalized.height(); ++y) {
        for (int x = 0; x < normalized.width(); ++x) {
            const QRgb pixel = normalized.pixel(x, y);
            if (qAlpha(pixel) != 0) {
                ++colorCounts[pixel];
            }
        }
    }
    if (colorCounts.empty()) {
        return false;
    }
    const auto background = std::max_element(
        colorCounts.cbegin(), colorCounts.cend(),
        [](const auto &left, const auto &right) { return left.second < right.second; });
    const int backgroundLuminance = qGray(background->first);
    for (const auto &[pixel, count] : colorCounts) {
        if (count < 1) {
            continue;
        }
        const int luminance = qGray(pixel);
        if (lightGlyph ? luminance > backgroundLuminance + 45
                       : luminance < backgroundLuminance - 45) {
            return true;
        }
    }
    return false;
}

bool hasColor(const QImage &image, const QColor &expected, int minimumPixels = 1)
{
    int matches = 0;
    const QImage normalized = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < normalized.height(); ++y) {
        for (int x = 0; x < normalized.width(); ++x) {
            const QColor color = normalized.pixelColor(x, y);
            if (color.alpha() > 0 && qAbs(color.red() - expected.red()) <= 2 &&
                qAbs(color.green() - expected.green()) <= 2 &&
                qAbs(color.blue() - expected.blue()) <= 2) {
                ++matches;
            }
        }
    }
    return matches >= minimumPixels;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    using ketupaview::AppearanceMode;
    using ketupaview::ui::TitleBarButton;
    using ketupaview::ui::TitleBarGlyph;
    using ketupaview::ui::themeColors;

    bool ok = true;
    constexpr std::array<TitleBarGlyph, 5> glyphs{
        TitleBarGlyph::Close, TitleBarGlyph::Fullscreen, TitleBarGlyph::Maximize,
        TitleBarGlyph::Minimize, TitleBarGlyph::Restore};

    for (const AppearanceMode mode : {AppearanceMode::Light, AppearanceMode::Dark}) {
        const auto colors = themeColors(mode);
        const QPalette palette = colors.applicationPalette();
        ok &= check(palette.color(QPalette::Window) == colors.surface &&
                        palette.color(QPalette::WindowText) == colors.text &&
                        palette.color(QPalette::ButtonText) == colors.text,
                    mode == AppearanceMode::Light ? "light palette has light surfaces and dark text"
                                                  : "dark palette has dark surfaces and light text");

        std::array<QImage, glyphs.size()> images;
        for (std::size_t index = 0; index < glyphs.size(); ++index) {
            TitleBarButton button(glyphs[index], mode);
            button.setObjectName(QStringLiteral("titleBarButtonTest"));
            button.setAttribute(Qt::WA_TransparentForMouseEvents);
            button.setPalette(palette);
            button.resize(42, 32);
            button.move(100, 100);
            button.show();
            app.processEvents();
            images[index] = renderButton(button);
            ok &= check(hasContrastingStroke(images[index], mode == AppearanceMode::Dark),
                        "each title-bar glyph paints in the active theme color");
            button.hide();
        }
        for (std::size_t left = 0; left < images.size(); ++left) {
            for (std::size_t right = left + 1; right < images.size(); ++right) {
                ok &= check(images[left] != images[right],
                            "title-bar glyphs render distinct shapes");
            }
        }

        TitleBarButton closeButton(TitleBarGlyph::Close, mode);
        closeButton.setAttribute(Qt::WA_TransparentForMouseEvents);
        closeButton.setPalette(palette);
        closeButton.resize(42, 32);
        closeButton.move(100, 100);
        closeButton.show();
        app.processEvents();
        QEnterEvent enter(QPointF(21, 16), QPointF(21, 16), QPointF(21, 16));
        QCoreApplication::sendEvent(&closeButton, &enter);
        const QImage hoverImage = renderButton(closeButton);
        ok &= check(hasColor(hoverImage, colors.closeHover, 100) &&
                        hasColor(hoverImage, Qt::white),
                    "close hover is a square red background with a white glyph");
        closeButton.setDown(true);
        const QImage pressedImage = renderButton(closeButton);
        ok &= check(hasColor(pressedImage, colors.closePressed),
                    "pressed close button uses its darker red state");

        const QImage highDpiImage = renderButton(closeButton, 2.0);
        const QSize expectedHighDpiSize(closeButton.width() * 2,
                                        closeButton.height() * 2);
        const bool highDpiSizeCorrect = highDpiImage.size() == expectedHighDpiSize;
        const bool highDpiBackgroundPainted =
            hasColor(highDpiImage, colors.closePressed, 100);
        const bool highDpiGlyphContrasts = hasContrastingStroke(highDpiImage, true);
        ok &= check(highDpiSizeCorrect && highDpiBackgroundPainted && highDpiGlyphContrasts,
                    "title-bar glyph paints at a 2x device pixel ratio");
    }

    return ok ? 0 : 1;
}
