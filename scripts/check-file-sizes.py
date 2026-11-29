#!/usr/bin/env python3
"""Fail when a src/**/*.cpp file exceeds AGENTS.md's 600-line review threshold.

A file may stay larger only when it is listed in ALLOWED with the reason it
is kept whole and the line count it may not grow beyond.
"""

from pathlib import Path
import sys

LIMIT = 600
ALLOWED = {
    # The composition root: window construction wires about forty callbacks,
    # and dispatchCommand maps every viewer command. The next cut would be a
    # command dispatcher of its own (see the APP-1 review notes). 839: wiring
    # of the self-updater (src/update/UpdateController owns its behaviour).
    # 846: wiring of the thumbnail overview (src/thumbnails/ThumbnailOverview
    # owns its window, generator and disk cache).
    "src/main_window.cpp": 846,
}


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
    errors = []
    for path in sorted((root / "src").rglob("*.cpp")):
        relative = path.relative_to(root).as_posix()
        lines = sum(1 for _ in path.open(encoding="utf-8"))
        allowed = ALLOWED.get(relative, LIMIT)
        if lines > allowed:
            reason = "allow-listed maximum" if relative in ALLOWED else "limit"
            errors.append(f"{relative}: {lines} lines, {reason} {allowed}")
    for message in errors:
        print(f"ERROR: {message}")
    if not errors:
        print(f"All src/**/*.cpp files are within {LIMIT} lines or their allow-listed size.")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
