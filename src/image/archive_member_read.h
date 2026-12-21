#pragma once

#include "archive/archive_backend.h"
#include "core/image_sequence.h"

#include <cstdint>

namespace ketupaview::ui {

// Reads the archive member `source` names, up to `maxBytes`, into the result
// or through `sink`. For archives other than ZIP/CBZ (whose indexed reader
// checks its own snapshot) the archive's size and modification time are
// compared with the listing's before and after the read, so a member of an
// archive that changed since it was listed is reported as an error instead
// of decoded. ZIP members found by a listing are read by their
// central-directory locator.
[[nodiscard]] ketupaview::archive::ReadResult readArchiveMember(
    const ImageReference &source, std::int64_t maxBytes,
    ketupaview::archive::MemberSink *sink = nullptr);

} // namespace ketupaview::ui
