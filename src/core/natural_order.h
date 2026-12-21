#pragma once

#include <QString>

namespace ketupaview {

// Natural, case-insensitive ordering with numeric runs compared by value.
[[nodiscard]] int compareNaturalNames(const QString &left, const QString &right);

} // namespace ketupaview
