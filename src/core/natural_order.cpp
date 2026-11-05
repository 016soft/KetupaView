#include <ketupaview/core/natural_order.h>

namespace ketupaview {
namespace {

// QChar::isDigit() accepts every Unicode decimal digit (Arabic-Indic,
// fullwidth, ...). Digit runs compare by value, so a lone digit facing a
// non-digit must also sort as its ASCII equivalent; comparing its raw code
// unit would place U+0661 after 'z' while '1' sorts before it, breaking the
// transitivity std::sort relies on.
ushort comparisonUnit(QChar character)
{
    if (character.isDigit()) {
        return static_cast<ushort>(u'0' + character.digitValue());
    }
    return character.toCaseFolded().unicode();
}

} // namespace

int compareNaturalNames(const QString &left, const QString &right)
{
    qsizetype leftIndex = 0;
    qsizetype rightIndex = 0;

    while (leftIndex < left.size() && rightIndex < right.size()) {
        const QChar leftChar = left.at(leftIndex);
        const QChar rightChar = right.at(rightIndex);
        if (leftChar.isDigit() && rightChar.isDigit()) {
            const qsizetype leftStart = leftIndex;
            const qsizetype rightStart = rightIndex;
            while (leftIndex < left.size() && left.at(leftIndex).isDigit()) {
                ++leftIndex;
            }
            while (rightIndex < right.size() && right.at(rightIndex).isDigit()) {
                ++rightIndex;
            }

            qsizetype leftSignificant = leftStart;
            qsizetype rightSignificant = rightStart;
            while (leftSignificant + 1 < leftIndex && left.at(leftSignificant).digitValue() == 0) {
                ++leftSignificant;
            }
            while (rightSignificant + 1 < rightIndex &&
                   right.at(rightSignificant).digitValue() == 0) {
                ++rightSignificant;
            }

            const qsizetype leftDigits = leftIndex - leftSignificant;
            const qsizetype rightDigits = rightIndex - rightSignificant;
            if (leftDigits != rightDigits) {
                return leftDigits < rightDigits ? -1 : 1;
            }
            for (qsizetype offset = 0; offset < leftDigits; ++offset) {
                const int leftDigit = left.at(leftSignificant + offset).digitValue();
                const int rightDigit = right.at(rightSignificant + offset).digitValue();
                if (leftDigit != rightDigit) {
                    return leftDigit < rightDigit ? -1 : 1;
                }
            }

            const qsizetype leftRun = leftIndex - leftStart;
            const qsizetype rightRun = rightIndex - rightStart;
            if (leftRun != rightRun) {
                return leftRun < rightRun ? -1 : 1;
            }
            continue;
        }

        const ushort leftFolded = comparisonUnit(leftChar);
        const ushort rightFolded = comparisonUnit(rightChar);
        if (leftFolded != rightFolded) {
            return leftFolded < rightFolded ? -1 : 1;
        }
        ++leftIndex;
        ++rightIndex;
    }

    if (leftIndex != left.size() || rightIndex != right.size()) {
        return leftIndex == left.size() ? -1 : 1;
    }
    return QString::compare(left, right, Qt::CaseSensitive);
}

} // namespace ketupaview
