#pragma once

#include <algorithm>

namespace ketupaview {

inline constexpr int DefaultDecodedImageCacheBudgetKiB = 256 * 1024;
inline constexpr int DefaultScaledImageCacheBudgetKiB = 64 * 1024;
inline constexpr int DefaultCollectionListingCacheBudgetKiB = 32 * 1024;
inline constexpr int DefaultDecodedImageCacheBudgetMiB =
    DefaultDecodedImageCacheBudgetKiB / 1024;
inline constexpr int DefaultScaledImageCacheBudgetMiB =
    DefaultScaledImageCacheBudgetKiB / 1024;
inline constexpr int DefaultCollectionListingCacheBudgetMiB =
    DefaultCollectionListingCacheBudgetKiB / 1024;
inline constexpr int DefaultOverallCacheBudgetMiB =
    DefaultDecodedImageCacheBudgetMiB + DefaultScaledImageCacheBudgetMiB +
    DefaultCollectionListingCacheBudgetMiB;
inline constexpr int MaximumOverallCacheBudgetMiB = 64 * 1024;

struct ImageCacheAllocationsMiB final {
    int decodedImages = 0;
    int scaledImages = 0;
    int collectionListings = 0;
};

[[nodiscard]] constexpr ImageCacheAllocationsMiB imageCacheAllocationsMiBForOverallBudget(
    int budgetMiB) noexcept
{
    const int safeBudgetMiB = std::clamp(budgetMiB, 0, MaximumOverallCacheBudgetMiB);
    const int decodedImagesMiB = safeBudgetMiB * 8 / 11;
    const int scaledImagesMiB = safeBudgetMiB * 2 / 11;
    return {decodedImagesMiB, scaledImagesMiB,
            safeBudgetMiB - decodedImagesMiB - scaledImagesMiB};
}

struct ImageCacheBudgets final {
    int decodedImagesKiB = 0;
    int scaledImagesKiB = 0;
    int collectionListingsKiB = 0;
};

// Preserve the current cache split (8:2:1) while distributing one aggregate
// MiB budget. The listing allocation gets any integer-division remainder so
// the three displayed allocations always add up to the requested total.
[[nodiscard]] constexpr ImageCacheBudgets imageCacheBudgetsForMiB(int budgetMiB) noexcept
{
    const ImageCacheAllocationsMiB allocations =
        imageCacheAllocationsMiBForOverallBudget(budgetMiB);
    return {allocations.decodedImages * 1024, allocations.scaledImages * 1024,
            allocations.collectionListings * 1024};
}

[[nodiscard]] constexpr ImageCacheBudgets imageCacheBudgetsForIndividualMiB(
    int decodedImagesMiB, int scaledImagesMiB, int collectionListingsMiB) noexcept
{
    const auto toKiB = [](int budgetMiB) constexpr {
        return std::clamp(budgetMiB, 0, MaximumOverallCacheBudgetMiB) * 1024;
    };
    return {toKiB(decodedImagesMiB), toKiB(scaledImagesMiB),
            toKiB(collectionListingsMiB)};
}

} // namespace ketupaview
