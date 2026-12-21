#include "preferences_page_navigator.h"

#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>

#include <algorithm>

PreferencesPageNavigator::PreferencesPageNavigator(QWidget *parent)
    : QWidget(parent)
    , list_(new QListWidget(this))
    , stack_(new QStackedWidget(this))
{
    setObjectName(QStringLiteral("preferencesPages"));
    list_->setObjectName(QStringLiteral("preferencesPageList"));
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setTextElideMode(Qt::ElideNone);
    list_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    stack_->setObjectName(QStringLiteral("preferencesPageStack"));

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(list_);
    layout->addWidget(stack_, 1);

    connect(list_, &QListWidget::currentRowChanged, stack_, &QStackedWidget::setCurrentIndex);
    // Titles are measured again when the font or style changes.
    list_->installEventFilter(this);
}

bool PreferencesPageNavigator::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == list_ &&
        (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)) {
        fitListToTitles();
    }
    return QWidget::eventFilter(watched, event);
}

int PreferencesPageNavigator::addPage(QWidget *page, const QString &title)
{
    // widgetResizable lets the page use the full width and grow to its
    // height-for-width; the scroll bars appear only when the window is
    // smaller than the page. The viewport paints nothing, so the page shows
    // the dialog's own palette.
    // In a narrow window a field moves below its label instead of making the
    // page wider than the window; wide windows keep label and field side by
    // side. Long translations (German, Italian) need this most.
    for (QFormLayout *form : page->findChildren<QFormLayout *>()) {
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    }
    auto *area = new QScrollArea(stack_);
    area->setObjectName(QStringLiteral("preferencesPageScrollArea"));
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->viewport()->setAutoFillBackground(false);
    area->setWidget(page);
    const int index = stack_->addWidget(area);
    list_->addItem(title);
    if (list_->currentRow() < 0) {
        list_->setCurrentRow(0);
    }
    fitListToTitles();
    return index;
}

int PreferencesPageNavigator::count() const
{
    return stack_->count();
}

int PreferencesPageNavigator::currentIndex() const
{
    return stack_->currentIndex();
}

int PreferencesPageNavigator::indexOf(const QWidget *page) const
{
    for (int index = 0; index < count(); ++index) {
        if (this->page(index) == page) {
            return index;
        }
    }
    return -1;
}

QWidget *PreferencesPageNavigator::page(int index) const
{
    const auto *area = qobject_cast<QScrollArea *>(stack_->widget(index));
    return area != nullptr ? area->widget() : nullptr;
}

QString PreferencesPageNavigator::pageTitle(int index) const
{
    const QListWidgetItem *item = list_->item(index);
    return item != nullptr ? item->text() : QString();
}

void PreferencesPageNavigator::setCurrentIndex(int index)
{
    if (index >= 0 && index < count()) {
        list_->setCurrentRow(index);
    }
}

void PreferencesPageNavigator::setCurrentPage(QWidget *page)
{
    setCurrentIndex(indexOf(page));
}

QListWidget *PreferencesPageNavigator::pageList() const noexcept
{
    return list_;
}

QStackedWidget *PreferencesPageNavigator::pageStack() const noexcept
{
    return stack_;
}

void PreferencesPageNavigator::fitListToTitles()
{
    // Wide enough for the longest translated title in the current font, so
    // nothing is cut off and the pages keep the remaining width.
    const int contentWidth = list_->sizeHintForColumn(0);
    const int margin = 2 * list_->frameWidth() +
                       2 * list_->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, list_);
    list_->setFixedWidth(contentWidth + margin + list_->fontMetrics().averageCharWidth() * 2);
}

QSize PreferencesPageNavigator::unscrolledSizeHint() const
{
    int pageWidth = 0;
    for (int index = 0; index < count(); ++index) {
        const QWidget *page = this->page(index);
        pageWidth = std::max(pageWidth, page->sizeHint().expandedTo(page->minimumSizeHint()).width());
    }
    // Wrapped notes are as tall as they need to be at that width.
    int pageHeight = 0;
    for (int index = 0; index < count(); ++index) {
        const QWidget *page = this->page(index);
        const int height = page->hasHeightForWidth() ? page->heightForWidth(pageWidth)
                                                     : page->sizeHint().height();
        pageHeight = std::max({pageHeight, height, page->minimumSizeHint().height()});
    }
    // Room for a vertical scroll bar too: shown once, for example while the
    // window was smaller, it would take that width from the page, wrap a
    // row, and so keep itself needed.
    const int scrollBar = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this);
    const int spacing = std::max(0, layout()->spacing());
    return {list_->width() + spacing + pageWidth + scrollBar,
            std::max(pageHeight, list_->sizeHint().height())};
}
