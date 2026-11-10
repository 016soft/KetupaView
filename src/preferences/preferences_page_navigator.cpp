#include "preferences_page_navigator.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QStyle>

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
    const int index = stack_->addWidget(page);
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
    return stack_->indexOf(page);
}

QWidget *PreferencesPageNavigator::page(int index) const
{
    return stack_->widget(index);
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
