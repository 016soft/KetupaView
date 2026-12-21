#include "window_status_display.h"

#include "image/image_canvas.h"
#include "image/image_decoder.h"
#include "theme/application_theme.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QFont>
#include <QLabel>
#include <QLocale>
#include <QMainWindow>
#include <QMenuBar>
#include <QStatusBar>
#include <QStringList>

#include <algorithm>

namespace {

// Sizes and dates use the system's regional formats, whatever language the
// interface uses: "1.5 MB" or "1,5 MB" as the system writes numbers.
QString readableFileSize(qint64 bytes)
{
    if (bytes < 0) {
        return QStringLiteral("—");
    }
    return QLocale::system().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

QString readableModifiedTime(const QDateTime &modified)
{
    if (!modified.isValid()) {
        return QStringLiteral("—");
    }
    const QLocale locale = QLocale::system();
    // The system's short time format (12- or 24-hour) has no seconds; the
    // status bar keeps them.
    QString timeFormat = locale.timeFormat(QLocale::ShortFormat);
    if (!timeFormat.contains(QLatin1Char('s'))) {
        timeFormat.replace(QStringLiteral("mm"), QStringLiteral("mm:ss"));
    }
    return locale.toString(modified, locale.dateFormat(QLocale::ShortFormat) +
                                         QLatin1Char(' ') + timeFormat);
}

} // namespace

WindowStatusDisplay::WindowStatusDisplay(QMainWindow *window, ImageCanvas *canvas,
                                         QMenuBar *menuBar)
    : QObject(window)
    , window_(window)
    , canvas_(canvas)
    , menuBar_(menuBar)
    , compactCounter_(new QLabel(canvas))
{
    compactCounter_->setObjectName(QStringLiteral("compactImageCounter"));
    compactCounter_->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont counterLabelFont = compactCounter_->font();
    counterLabelFont.setPointSizeF(std::max(8.0, counterLabelFont.pointSizeF() - 1.0));
    compactCounter_->setFont(counterLabelFont);
    compactCounter_->hide();
}

QLabel *WindowStatusDisplay::compactCounter() const noexcept
{
    return compactCounter_;
}

void WindowStatusDisplay::update(const ketupaview::ViewerPreferences &preferences,
                                 const ketupaview::ImageSequence &sequence,
                                 const QString &currentPath, const QString &currentEntryPath,
                                 const QString &imageFormat, int imageInformationTopInset)
{
    updateCompactCounter(preferences, sequence);
    updateImageInformation(preferences, sequence, currentPath, currentEntryPath, imageFormat,
                           imageInformationTopInset);
    updateStatusBar(preferences, sequence);
}

void WindowStatusDisplay::updateCompactCounter(
    const ketupaview::ViewerPreferences &preferences,
    const ketupaview::ImageSequence &sequence)
{
    // Unset theme colors follow the Dark/Light appearance; the opacity
    // preference scales the background's own alpha.
    const ketupaview::ui::ThemeColors colors =
        ketupaview::ui::themeColors(preferences.appearanceMode);
    QColor background = counterTheme_.background.value_or(colors.surface);
    background.setAlpha(qRound(background.alpha() *
                               std::clamp(preferences.imageOverlayOpacityPercent, 0, 100) / 100.0));
    const QColor text = counterTheme_.textColor.value_or(colors.text);
    const QString styleSheet =
        QStringLiteral("QLabel { color: rgba(%1, %2, %3, %4); "
                       "background-color: rgba(%5, %6, %7, %8); "
                       "border-radius: %9px; padding: %10px %11px; }")
            .arg(text.red())
            .arg(text.green())
            .arg(text.blue())
            .arg(text.alpha())
            .arg(background.red())
            .arg(background.green())
            .arg(background.blue())
            .arg(background.alpha())
            .arg(counterTheme_.cornerRadius)
            .arg(counterTheme_.verticalPadding)
            .arg(counterTheme_.horizontalPadding);
    const bool styleChanged = styleSheet != compactCounterStyleSheet_;
    if (styleChanged) {
        compactCounter_->setStyleSheet(styleSheet);
        compactCounterStyleSheet_ = styleSheet;
    }
    const std::size_t imageCount = sequence.count();
    const QString counterText = imageCount == 0
                                    ? QString()
                                    : QStringLiteral("%1/%2")
                                          .arg(static_cast<qulonglong>(sequence.currentIndex() + 1))
                                          .arg(static_cast<qulonglong>(imageCount));
    const bool counterTextChanged = compactCounter_->text() != counterText;
    if (counterTextChanged) {
        compactCounter_->setText(counterText);
    }
    const bool menuBarAutoHidden = !preferences.alwaysShowMenuBar && menuBar_->isHidden();
    const bool statusBarAutoHidden = preferences.hideStatusBarWithMenuBar && menuBarAutoHidden;
    const bool visible = preferences.showStatusBar && statusBarAutoHidden &&
                         preferences.showCompactImageCounter && imageCount > 0;
    const bool wasHidden = compactCounter_->isHidden();
    if (wasHidden == visible) {
        compactCounter_->setVisible(visible);
    }
    if (visible) {
        if (counterTextChanged || wasHidden || styleChanged) {
            compactCounter_->adjustSize();
        }
        positionCompactCounter(preferences.compactCounterPosition);
        if (wasHidden) {
            compactCounter_->raise();
        }
    }
}

void WindowStatusDisplay::updateImageInformation(
    const ketupaview::ViewerPreferences &preferences,
    const ketupaview::ImageSequence &sequence, const QString &currentPath,
    const QString &currentEntryPath, const QString &imageFormat,
    int imageInformationTopInset)
{
    const auto position = preferences.imageInformationPosition;
    if (!preferences.showExifInformation || currentPath.isEmpty() || !canvas_->hasImage()) {
        canvas_->setImageInformationOverlay({}, false, position,
                                            preferences.imageOverlayOpacityPercent,
                                            imageInformationTopInset);
        return;
    }

    const ketupaview::ImageReference *source = sequence.hasCurrent() ? &sequence.currentPage()
                                                                    : nullptr;
    const QString fileName = QFileInfo(currentEntryPath.isEmpty() ? currentPath : currentEntryPath)
                                 .fileName();
    const QFileInfo fileInfo(currentPath);
    const qint64 fileSize = source != nullptr && source->fileSizeBytes >= 0
                                ? static_cast<qint64>(source->fileSizeBytes)
                                : fileInfo.size();
    QDateTime modified;
    if (source != nullptr && source->modifiedTimeSeconds >= 0) {
        modified = QDateTime::fromSecsSinceEpoch(source->modifiedTimeSeconds).toLocalTime();
    } else {
        modified = fileInfo.lastModified();
    }
    const QString modifiedText = readableModifiedTime(modified);
    QString format = imageFormat;
    if (format.isEmpty() && source != nullptr) {
        format = ketupaview::ui::imageFormatFromSource(*source);
    }
    const QSize dimensions = videoSize_.value_or(canvas_->imageSize());
    const QString dimensionsAndType = QStringLiteral("%1×%2 (%3)")
                                         .arg(dimensions.width())
                                         .arg(dimensions.height())
                                          .arg(format.isEmpty()
                                                   ? QCoreApplication::translate("MainWindow", "Image")
                                                   : format);
    const QString information = QStringList{
        fileName,
        readableFileSize(fileSize),
        modifiedText,
        dimensionsAndType,
    }.join(QLatin1Char('\n'));
    canvas_->setImageInformationOverlay(information, true, position,
                                        preferences.imageOverlayOpacityPercent,
                                        imageInformationTopInset);
}

void WindowStatusDisplay::positionCompactCounter(ketupaview::CompactCounterPosition position)
{
    if (!compactCounter_->isVisible()) {
        return;
    }
    const int margin = counterTheme_.margin;
    const int xLeft = margin;
    const int xRight = std::max(margin, canvas_->width() - compactCounter_->width() - margin);
    const int yTop = margin;
    const int yBottom = std::max(margin, canvas_->height() - compactCounter_->height() - margin);
    QPoint counterPosition(xLeft, yBottom);
    switch (position) {
    case ketupaview::CompactCounterPosition::BottomLeft:
        counterPosition = QPoint(xLeft, yBottom);
        break;
    case ketupaview::CompactCounterPosition::BottomRight:
        counterPosition = QPoint(xRight, yBottom);
        break;
    case ketupaview::CompactCounterPosition::TopLeft:
        counterPosition = QPoint(xLeft, yTop);
        break;
    case ketupaview::CompactCounterPosition::TopRight:
        counterPosition = QPoint(xRight, yTop);
        break;
    }
    compactCounter_->move(counterPosition);
}

void WindowStatusDisplay::setTheme(const ketupaview::ui::themes::ViewerTheme &theme)
{
    counterTheme_ = theme.counter;
    canvas_->setImageInformationTheme(theme.information);
}

void WindowStatusDisplay::setVideoSize(std::optional<QSize> size)
{
    videoSize_ = size;
}

void WindowStatusDisplay::updateStatusBar(const ketupaview::ViewerPreferences &preferences,
                                          const ketupaview::ImageSequence &sequence)
{
    QStatusBar *bar = window_->statusBar();
    if (!preferences.showStatusBar || !canvas_->hasImage()) {
        return;
    }
    QStringList information;
    const QSize dimensions = videoSize_.value_or(canvas_->imageSize());
    if (preferences.showImageInformation && !dimensions.isEmpty()) {
        information.append(QCoreApplication::translate("MainWindow", "%1 × %2").arg(dimensions.width())
                               .arg(dimensions.height()));
    }
    if (preferences.showZoomInformation && !videoSize_) {
        information.append(QCoreApplication::translate("MainWindow", "%1%").arg(qRound(canvas_->zoomScale() * 100.0)));
    }
    if (sequence.count() > 0) {
        information.append(QCoreApplication::translate("MainWindow", "%1/%2")
                               .arg(static_cast<qulonglong>(sequence.currentIndex() + 1))
                               .arg(static_cast<qulonglong>(sequence.count())));
    }
    bar->showMessage(information.join(QStringLiteral(" · ")));
}
