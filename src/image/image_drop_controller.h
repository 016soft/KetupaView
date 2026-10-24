#pragma once

#include <QObject>
#include <QString>

#include <functional>

class QMainWindow;
class QMimeData;
class QWidget;
class QEvent;

namespace ketupaview::ui {

class ImageDropController final : public QObject {
public:
    using OpenImage = std::function<void(const QString &)>;

    ImageDropController(QMainWindow *window, QWidget *canvas, QWidget *centralContainer,
                        OpenImage openImage, QObject *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    [[nodiscard]] QString firstLocalPath(const QMimeData *mimeData) const;

    QMainWindow *window_ = nullptr;
    QWidget *canvas_ = nullptr;
    QWidget *centralContainer_ = nullptr;
    OpenImage openImage_;
};

} // namespace ketupaview::ui
