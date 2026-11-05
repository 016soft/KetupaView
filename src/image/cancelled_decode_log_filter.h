#pragma once

namespace ketupaview::ui {

// A decode cancelled through CancellableReadDevice ends its input early, and
// Qt's JPEG plugin then logs "Corrupt JPEG data: premature end of data
// segment" for an image that is discarded anyway. Fast navigation cancels
// many decodes, so this filter drops the JPEG plugin's warnings while the
// current thread's decode is cancelled. Qt calls the message handler on the
// thread that logs, which is the decoding worker. All other messages, and
// warnings about genuinely truncated files, pass to the previous handler.
// Installing it more than once has no further effect.
void installCancelledDecodeLogFilter();

} // namespace ketupaview::ui
