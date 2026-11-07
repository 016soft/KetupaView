#pragma once

class QLabel;
class QString;
class QWidget;

// Information and status notes in Preferences. A word-wrapped QLabel's
// minimum size only covers one line, so on a page with no spare height (a
// long page, a larger desktop font) the layout gives the note a single line
// and cuts the rest off. These notes keep their minimum height equal to the
// wrapped text height at their current width, so the page and dialog make
// room for every line in any Qt style or font, and no more.

// Turns `label` into such a note (word wrap on, no minimum width).
void makeWrappedNote(QLabel *label);
// A new note with `text`, a child of `parent`.
[[nodiscard]] QLabel *createWrappedNote(const QString &text, QWidget *parent);
