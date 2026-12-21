#!/usr/bin/env python3
"""Enforce AGENTS.md's file-size review threshold for src/**/*.cpp.

A file over LIMIT lines fails unless ALLOWED lists it. Every allow-list entry
must say why the file is kept whole ("reason") and what the next split is
("planned_split"), and its "max" is a ratchet: the file may not grow past it,
and the entry fails once the file is back under LIMIT (remove it then).

Files within NEAR_LIMIT_SHARE of LIMIT are listed as a notice without failing,
so a file creeping up to the limit is visible before it is trimmed just
enough to pass.
"""

from pathlib import Path
import sys

LIMIT = 600
# Files at or above this share of LIMIT are reported (not failed).
NEAR_LIMIT_SHARE = 0.9
ALLOWED = {
    "src/app/main_window.cpp": {
        "max": 687,
        "reason": (
            "The composition root: the constructor wires about fifteen components "
            "through their callbacks (video playback, source session, slideshow, "
            "menus and actions, commands), applyPreferences() fans the preferences "
            "out to them, and the Qt event handlers forward to the window chrome. "
            "Command handling lives in ViewerCommandDispatcher and "
            "NavigationCommands."
        ),
        "planned_split": (
            "Let ImageLoadingController and ImageNavigationController apply their "
            "own preferences (as ImageCanvas and WindowChrome do) once "
            "image_loading_controller.cpp has room, and move the video-page "
            "callbacks (frames, errors, size and state changes) into a component "
            "that owns the video/canvas/status coordination."
        ),
    },
}


def line_count(path: Path) -> int:
    with path.open(encoding="utf-8") as file:
        return sum(1 for _ in file)


def check(root: Path, allowed: dict) -> tuple[list[str], list[str]]:
    """Returns (errors, notices) for the tree at `root`."""
    errors = []
    notices = []
    for relative, entry in sorted(allowed.items()):
        for field in ("max", "reason", "planned_split"):
            if not entry.get(field):
                errors.append(f"{relative}: allow-list entry needs a non-empty {field!r}")
        if not (root / relative).is_file():
            errors.append(f"{relative}: allow-listed but missing; remove the entry")

    near_limit = int(LIMIT * NEAR_LIMIT_SHARE)
    for path in sorted((root / "src").rglob("*.cpp")):
        relative = path.relative_to(root).as_posix()
        lines = line_count(path)
        entry = allowed.get(relative)
        if entry is not None:
            maximum = entry.get("max") or LIMIT
            if lines <= LIMIT:
                errors.append(
                    f"{relative}: {lines} lines is within the {LIMIT}-line limit; "
                    "remove its allow-list entry")
            elif lines > maximum:
                errors.append(f"{relative}: {lines} lines, allow-listed maximum {maximum}")
            elif lines < maximum:
                notices.append(
                    f"{relative}: {lines} lines, allow-listed maximum {maximum}; "
                    f"lower the maximum to {lines}")
            else:
                notices.append(f"{relative}: {lines} lines, allow-listed at its maximum")
        elif lines > LIMIT:
            errors.append(f"{relative}: {lines} lines, limit {LIMIT}")
        elif lines >= near_limit:
            notices.append(f"{relative}: {lines} lines, near the {LIMIT}-line limit")
    return errors, notices


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
    errors, notices = check(root, ALLOWED)
    for message in notices:
        print(f"NOTICE: {message}")
    for message in errors:
        print(f"ERROR: {message}")
    if not errors:
        print(f"All src/**/*.cpp files are within {LIMIT} lines or their allow-listed size.")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
