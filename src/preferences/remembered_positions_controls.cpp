#include "remembered_positions_controls.h"

#include <ketupaview/core/viewer_preferences.h>

#include "../image/collection_position_store.h"

#include <QCheckBox>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QWidget>

#include <utility>

RememberedPositionsControls::RememberedPositionsControls(QCheckBox *rememberPositions,
                                                         int expiryDays,
                                                         RememberedPositionsAccess access,
                                                         QWidget *page)
    : QObject(page)
    , page_(page)
    , access_(std::move(access))
{
    expiryDays_ = new QSpinBox(page);
    expiryDays_->setObjectName(QStringLiteral("rememberedPositionExpiryDays"));
    expiryDays_->setRange(0, ketupaview::MaximumRememberedPositionExpiryDays);
    expiryDays_->setSpecialValueText(tr("Never"));
    expiryDays_->setSuffix(tr(" days"));
    expiryDays_->setToolTip(
        tr("Folders and archives not revisited for this long are forgotten. At most %1 are "
           "remembered.")
            .arg(ketupaview::ui::CollectionPositionStore::MaximumStoredPositions));
    setExpiryDays(expiryDays);

    clear_ = new QPushButton(tr("Forget remembered images…"), page);
    clear_->setObjectName(QStringLiteral("clearRememberedPositions"));
    clear_->setEnabled(access_.count && access_.clear);
    connect(clear_, &QPushButton::clicked, this, [this] { offerToClear(false); });
    // Only the user's own click, not "Restore defaults", offers to forget.
    connect(rememberPositions, &QCheckBox::clicked, this, [this](bool checked) {
        if (!checked) {
            offerToClear(true);
        }
    });
}

QSpinBox *RememberedPositionsControls::expiryDaysBox() const noexcept
{
    return expiryDays_;
}

QPushButton *RememberedPositionsControls::clearButton() const noexcept
{
    return clear_;
}

int RememberedPositionsControls::expiryDays() const
{
    return expiryDays_->value();
}

void RememberedPositionsControls::setExpiryDays(int days)
{
    expiryDays_->setValue(days);
}

void RememberedPositionsControls::offerToClear(bool turnedOff)
{
    if (!access_.count || !access_.clear) {
        return;
    }
    QPointer<RememberedPositionsControls> guard(this);
    access_.count([guard, turnedOff](int count) {
        if (!guard || !guard->page_) {
            return;
        }
        QWidget *parent = guard->page_;
        if (count <= 0) {
            if (!turnedOff) {
                QMessageBox::information(parent, tr("Remembered images"),
                                         tr("No folder or archive has a remembered image."));
            }
            return;
        }
        const QString question =
            turnedOff ? tr("KetupaView remembers the last viewed image of %1 folders and "
                           "archives. Forget them now?")
                            .arg(count)
                      : tr("Forget the last viewed image of %1 folders and archives?").arg(count);
        if (QMessageBox::question(parent, tr("Remembered images"), question) !=
                QMessageBox::Yes ||
            !guard) {
            return;
        }
        guard->access_.clear([](int) {});
    });
}
