#pragma once

#include <cstdint>

namespace ketupaview {

// Installed physical memory in MiB, or 0 when the platform does not report it.
// Used to size the default cache budget and to reject stored budgets larger
// than the machine (see image_cache_budget.h).
[[nodiscard]] std::int64_t physicalMemoryMiB() noexcept;

} // namespace ketupaview
