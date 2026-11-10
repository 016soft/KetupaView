#pragma once

#include <QKeySequence>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace ketupaview::ui {

// Keyboard ownership between KetupaView and the embedded mpv player.
//
// KetupaView's own shortcuts always win: Qt consumes them as QAction
// shortcuts before a key press reaches the video view. Every other key is
// forwarded to mpv by its mpv key name. To keep the user's mpv input.conf
// consistent with that, the bindings for KetupaView-owned keys are removed
// from a filtered copy of input.conf before mpv loads it.
//
// Keys are compared in one canonical mpv form: modifiers in the order
// Shift+Ctrl+Alt+Meta, Shift folded into letters ("Shift+r" == "R"), named
// keys upper-case ("left" == "LEFT") and '#' spelled "SHARP".

// The mpv name of a key press, or an empty string for keys mpv cannot bind
// (lone modifiers, unknown keys). `text` is the event's text, which supplies
// the character of layout-dependent keys; it may be empty.
[[nodiscard]] QString mpvKeyName(int qtKey, Qt::KeyboardModifiers modifiers,
                                 const QString &text = {});

// Canonical form of one mpv key name as written in input.conf; empty when it
// is not a key name.
[[nodiscard]] QString canonicalMpvKey(const QString &mpvKey);

// Canonical mpv names of single-chord shortcuts. Multi-chord sequences are
// skipped: mpv never sees their first chord as a plain key press.
[[nodiscard]] QSet<QString> reservedMpvKeys(const QList<QKeySequence> &shortcuts);

struct MpvInputConfFilterResult final {
    QString content;
    // input.conf key names whose bindings were removed, in file order.
    QStringList removedKeys;
};

// Comments out the input.conf bindings whose key, or the first key of a key
// sequence, is reserved. Comments, sections and other lines are kept as-is.
[[nodiscard]] MpvInputConfFilterResult filterMpvInputConf(const QString &content,
                                                          const QSet<QString> &reservedKeys);

} // namespace ketupaview::ui
