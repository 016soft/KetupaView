#pragma once

#include <QString>

namespace ketupaview::platform::windows_detail {

// Who owns a per-user Windows registration. Every key KetupaView writes
// records its executable under OwnerValueName(); the executable id (16 hex
// digits of a SHA-256 of the case-folded path) keeps the registrations of
// several portable copies apart. Platform-neutral so it can be tested
// everywhere; only the Windows backend writes registry keys.

// Name of the registry value that holds the owning executable.
[[nodiscard]] QString ownerValueName();
// The absolute (canonical when it exists) path, with native separators.
[[nodiscard]] QString normalizedExecutable(const QString &executablePath);
// Same for every spelling of one executable path; differs between copies.
[[nodiscard]] QString executableId(const QString &executablePath);

} // namespace ketupaview::platform::windows_detail
