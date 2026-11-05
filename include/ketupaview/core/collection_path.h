#pragma once

#include <QString>

namespace ketupaview {

// Canonical spelling of a folder or archive location for identity checks:
// separators normalized to '/', '.' and '..' resolved, and case-folded on
// Windows where file names are case-insensitive. The listing cache, the
// collection navigator, the position store and navigation all key by this,
// so they must agree on one implementation. The path is not made absolute.
[[nodiscard]] QString normalizedCollectionPath(const QString &path);

} // namespace ketupaview
