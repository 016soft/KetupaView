#pragma once

#include <ketupaview/core/image_sequence.h>

#include <QString>

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace ketupaview::ui {

// Which page to show when an archive is opened, decided from its listed
// pages. A requested member path (e.g. from the command line) wins, then a
// requested index, otherwise the preferred page (remembered position or
// first page). Kept free of navigation state so the rules can be tested.
struct ArchiveOpenTarget final {
    ImageReference page;
    // Translated, user-facing reason when the request cannot be satisfied.
    QString error;
};

[[nodiscard]] ArchiveOpenTarget selectArchiveOpenTarget(
    const std::vector<ImageReference> &pages, const QString &requestedEntryPath,
    std::optional<std::size_t> requestedIndex,
    const std::function<ImageReference()> &preferredPage);

} // namespace ketupaview::ui
