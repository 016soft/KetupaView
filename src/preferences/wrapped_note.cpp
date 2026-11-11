#include "wrapped_note.h"

#include <QEvent>
#include <QLabel>
#include <QObject>
#include <QWidget>

namespace {

// Follows the note's width and text: after each resize, font, style or text
// change its height is fixed to the height-for-width at the current width. Only a
// visible note is measured: before the first show its width is a
// placeholder, and measuring then would make the dialog open far too tall.
// Setting the same height again does not trigger another layout pass, so this
// settles after one round.
class WrappedNoteHeight final : public QObject {
public:
    explicit WrappedNoteHeight(QLabel *label)
        : QObject(label)
        , label_(label)
    {
        label->installEventFilter(this);
        // setText() asks the parent for a new layout; that is the dependable
        // sign of a text change (a repaint may never happen, for example in
        // a non-interactive Windows session).
        if (QWidget *parent = label->parentWidget()) {
            parent->installEventFilter(this);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == label_->parentWidget() && event->type() == QEvent::LayoutRequest) {
            update();
        } else if (watched == label_) {
            switch (event->type()) {
            case QEvent::Resize:
            case QEvent::FontChange:
            case QEvent::StyleChange:
            case QEvent::Show:
                update();
                break;
            default:
                break;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void update()
    {
        if (!label_->isVisible()) {
            return;
        }
        if (label_->text().isEmpty() || label_->width() <= 0) {
            label_->setMinimumHeight(0);
            label_->setMaximumHeight(QWIDGETSIZE_MAX);
            return;
        }
        // Exactly as tall as its text: never cut off, and extra page height
        // goes elsewhere instead of into a gap around the note.
        const int height = label_->heightForWidth(label_->width());
        if (height > 0 && (label_->minimumHeight() != height || label_->maximumHeight() != height)) {
            label_->setFixedHeight(height);
        }
    }

    QLabel *label_ = nullptr;
};

} // namespace

void makeWrappedNote(QLabel *label)
{
    label->setWordWrap(true);
    label->setMinimumWidth(0);
    new WrappedNoteHeight(label);
}

QLabel *createWrappedNote(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    makeWrappedNote(label);
    return label;
}
