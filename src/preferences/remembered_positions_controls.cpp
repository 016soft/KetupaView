#include "remembered_positions_controls.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QCheckBox>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QWidget>

#include <utility>

RememberedPositionsControls::RememberedPositionsControls(QCheckBox *rememberPositions,
                                                         int limit,
                                                         RememberedPositionsAccess access,
                                                         QWidget *page)
    : QObject(page)
    , page_(page)
    , access_(std::move(access))
{
    limit_ = new QSpinBox(page);
    limit_->setObjectName(QStringLiteral("rememberedPositionLimit"));
    // The minimum, -1, is shown as "Unlimited".
    limit_->setRange(ketupaview::UnlimitedRememberedPositions,
                     ketupaview::MaximumRememberedPositionLimit);
    limit_->setSpecialValueText(tr("Unlimited"));
    limit_->setToolTip(
        tr("When more folders and archives are remembered, the ones viewed longest ago are "
           "forgotten."));
    setLimit(limit);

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

QSpinBox *RememberedPositionsControls::limitBox() const noexcept
{
    return limit_;
}

QPushButton *RememberedPositionsControls::clearButton() const noexcept
{
    return clear_;
}

int RememberedPositionsControls::limit() const
{
    return limit_->value();
}

void RememberedPositionsControls::setLimit(int limit)
{
    limit_->setValue(limit < 0 ? ketupaview::UnlimitedRememberedPositions : limit);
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
